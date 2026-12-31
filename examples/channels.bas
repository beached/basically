' A pipeline of tasks: one makes numbers, several test which are prime, and Main
' adds up what they find.  Channels pass the values from one to the next:
'
'   basically -O2 examples/channels.bas -o channels
'   ./channels
import std.channel
import std.task

const limit = 100000

function IsPrime( n as Int64 ) as Boolean
	if n < 2 then
		return false
	endif
	var divisor = 2
	while divisor * divisor <= n
		if n % divisor = 0 then
			return false
		endif
		divisor = divisor + 1
	wend
	return true
endfunction

function Numbers( readonly numbers as std.channel.Sender( of Int64 ) )
	for n = 0 to limit
		numbers.send( n )
	next
endfunction

' Takes numbers until there are no more, and sends on the primes
function Sieve( readonly numbers as std.channel.Receiver( of Int64 ), readonly primes as std.channel.Sender( of Int64 ) )
	while true
		var n = numbers.receive( )
		if not n.has_value( ) then
			return
		endif
		var value = n.take( )
		if IsPrime( value ) then
			primes.send( value )
		endif
	wend
endfunction

function Main( ) as Int32
	var numbers as std.channel.Sender( of Int64 )
	var to_test as std.channel.Receiver( of Int64 )
	std.channel.open( numbers, to_test, 64 )
	var found as std.channel.Sender( of Int64 )
	var primes as std.channel.Receiver( of Int64 )
	std.channel.open( found, primes, 64 )

	' Each task has its own copy of the ends it uses
	var tasks as std.Task( of std.task.Done )[]
	tasks.append( std.task.run( function( ) Numbers( numbers ) ) )
	for worker = 0 to 4
		tasks.append( std.task.run( function( ) Sieve( to_test, found ) ) )
	next
	' A channel closes when its last Sender goes, so Main lets go of those it
	' still has
	numbers.close( )
	found.close( )

	var count = 0
	var sum = 0
	while true
		var prime = primes.receive( )
		if not prime.has_value( ) then
			std.io.println( "{} primes below {}, which add up to {}", count, limit, sum )
			return 0
		endif
		count = count + 1
		sum = sum + prime.take( )
	wend
endfunction

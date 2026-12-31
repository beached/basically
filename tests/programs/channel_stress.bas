' EXPECT: exit 0
' OUTPUT: unique 40000 of 40000
' OUTPUT: in order true
' OUTPUT: opened 2000
' OUTPUT: raced true
' OUTPUT: polled 5000
' OUTPUT: stages 1000
' Many producers and consumers, and channels made, closed and raced over and over
import std.channel
import std.task
import std.time

const producers = 20
const each = 2000

function Produce( readonly sender as std.channel.Sender( of Int64 ), id as Int64 )
	for i = 0 to each
		sender.send( id * each + i )
	next
endfunction

function Collect( readonly receiver as std.channel.Receiver( of Int64 ) ) as Int64[]
	var got as Int64[]
	while true
		var value = receiver.receive( )
		if not value.has_value( ) then
			return got
		endif
		got.append( value.take( ) )
	wend
endfunction

' Each value arrives once
function Unique( )
	var sender as std.channel.Sender( of Int64 )
	var receiver as std.channel.Receiver( of Int64 )
	std.channel.open( sender, receiver, 3 )
	var consumers as std.Task( of Int64[] )[]
	for i = 0 to 20
		consumers.append( std.task.run( function( ) Collect( receiver ) ) )
	next
	var sending as std.Task( of std.task.Done )[]
	for id = 0 to producers
		sending.append( std.task.run( function( ) Produce( sender, id ) ) )
	next
	sender.close( )
	while sending.size( ) > 0
		_ = std.task.wait( sending.pop( ) )
	wend
	var seen = Int64[producers * each]
	var count = 0
	while consumers.size( ) > 0
		var got = std.task.wait( consumers.pop( ) )
		foreach value in got
			seen[value] = seen[value] + 1
			count = count + 1
		next
	wend
	var once = 0
	foreach times in seen
		if times = 1 then
			once = once + 1
		endif
	next
	std.io.println( "unique {} of {}", once, count )
endfunction

' The values of one producer stay in the order it sent them
function Ordered( )
	var sender as std.channel.Sender( of Int64 )
	var receiver as std.channel.Receiver( of Int64 )
	std.channel.open( sender, receiver, 1 )
	var sending as std.Task( of std.task.Done )[]
	for id = 0 to producers
		sending.append( std.task.run( function( ) Produce( sender, id ) ) )
	next
	sender.close( )
	var next_of = Int64[producers]
	var ordered = true
	while true
		var value = receiver.receive( )
		if not value.has_value( ) then
			std.io.println( "in order {}", ordered )
			return
		endif
		var n = value.take( )
		if n % each <> next_of[n / each] then
			ordered = false
		endif
		next_of[n / each] = next_of[n / each] + 1
	wend
endfunction

function Reopen( )
	var opened = 0
	for i = 0 to 2000
		var sender as std.channel.Sender( of String )
		var receiver as std.channel.Receiver( of String )
		std.channel.open( sender, receiver, 1 + i % 3 )
		sender.send( std.format( "a long heap string {}", i ) )
		if i % 2 = 0 then
			sender.close( )
		else
			receiver.close( )
		endif
		opened = opened + 1
	next
	std.io.println( "opened {}", opened )
endfunction

function SendUntilClosed( readonly sender as std.channel.Sender( of String ) ) as Int64
	var sent = 0
	try
		while true
			sender.send( std.format( "a long heap string {}", sent ) )
			sent = sent + 1
		wend
	catch( _ as std.channel.ClosedError )
	endtry
	return sent
endfunction

function TakeSome( readonly receiver as std.channel.Receiver( of String ), count as Int64 )
	for i = 0 to count
		_ = receiver.receive( )
	next
endfunction

' Receivers go while senders are sending
function Races( )
	var right = true
	for round = 0 to 200
		var sender as std.channel.Sender( of String )
		var receiver as std.channel.Receiver( of String )
		std.channel.open( sender, receiver, 2 )
		var first = std.task.run( function( ) SendUntilClosed( sender ) )
		var second = std.task.run( function( ) SendUntilClosed( sender ) )
		var taker = std.task.run( function( ) TakeSome( receiver, round % 7 ) )
		receiver.close( )
		_ = std.task.wait( taker )
		var sent = std.task.wait( first ) + std.task.wait( second )
		if sent < round % 7 then
			right = false
		endif
	next
	std.io.println( "raced {}", right )
endfunction

' Very short time limits, so that they run out as values arrive
function Poll( )
	var sender as std.channel.Sender( of Int64 )
	var receiver as std.channel.Receiver( of Int64 )
	std.channel.open( sender, receiver, 1 )
	var producer = std.task.run( function( )
		for i = 0 to 5000
			var unsent = sender.try_send_for( i, std.time.microseconds( 1 ) )
			while unsent.has_value( )
				unsent = sender.try_send_for( unsent.take( ), std.time.microseconds( 1 ) )
			wend
		next
	endfunction )
	sender.close( )
	var count = 0
	while not receiver.is_closed( )
		var value = receiver.try_receive_for( std.time.microseconds( 1 ) )
		if value.has_value( ) then
			if value.take( ) <> count then
				break
			endif
			count = count + 1
		endif
	wend
	std.io.println( "polled {}", count )
	_ = std.task.wait( producer )
endfunction

function Pass( readonly from_stage as std.channel.Receiver( of Int64 ), readonly sink as std.channel.Sender( of Int64 ) )
	while true
		var value = from_stage.receive( )
		if not value.has_value( ) then
			return
		endif
		sink.send( value.take( ) + 1 )
	wend
endfunction

' Far more stages than there are threads, each waiting for the one before
function Stages( )
	var sender as std.channel.Sender( of Int64 )
	var receiver as std.channel.Receiver( of Int64 )
	std.channel.open( sender, receiver, 1 )
	var stages as std.Task( of std.task.Done )[]
	for i = 0 to 100
		var sink as std.channel.Sender( of Int64 )
		var next_one as std.channel.Receiver( of Int64 )
		std.channel.open( sink, next_one, 1 )
		stages.append( std.task.run( function( ) Pass( receiver, sink ) ) )
		receiver = next_one
	next
	var total = 0
	for round = 0 to 10
		sender.send( 0 )
		var value = receiver.receive( )
		total = total + value.take( )
	next
	sender.close( )
	while stages.size( ) > 0
		_ = std.task.wait( stages.pop( ) )
	wend
	std.io.println( "stages {}", total )
endfunction

function Main( ) as Int32
	Unique( )
	Ordered( )
	Reopen( )
	Races( )
	Poll( )
	Stages( )
	return 0
endfunction

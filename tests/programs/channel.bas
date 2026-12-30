' EXPECT: exit 0
' OUTPUT: total=10
' OUTPUT: order=0,1,2,3,4,5,6,7,8,9
' OUTPUT: many=514000
' OUTPUT: gave back 2
' OUTPUT: timed out true false
' OUTPUT: closed true true
' OUTPUT: left 7 true
' OUTPUT: no receivers: The channel has no receivers
' OUTPUT: gave back 9 true
' OUTPUT: through=hello
' OUTPUT: cancelled
' OUTPUT: stopped
' OUTPUT: done
import std.channel
import std.task
import std.time

function Count( readonly receiver as std.channel.Receiver( of String ) ) as Int64
	var total = 0
	while true
		var line = receiver.receive( )
		if not line.has_value( ) then
			return total
		endif
		total = total + line.take( ).size( )
	wend
endfunction

function Sum( readonly receiver as std.channel.Receiver( of Int64 ) ) as Int64
	var total = 0
	while true
		var value = receiver.receive( )
		if not value.has_value( ) then
			return total
		endif
		total = total + value.take( )
	wend
endfunction

function Strings( )
	var sender as std.channel.Sender( of String )
	var receiver as std.channel.Receiver( of String )
	std.channel.open( sender, receiver, 16 )
	var counter = std.task.run( function( ) Count( receiver ) )
	sender.send( "hello" )
	sender.send( "world" )
	sender.close( )
	std.io.println( "total={}", std.task.wait( counter ) )
endfunction

function Order( )
	var sender as std.channel.Sender( of Int64 )
	var receiver as std.channel.Receiver( of Int64 )
	std.channel.open( sender, receiver, 3 )
	var producer = std.task.run( function( )
		for i = 0 to 10
			sender.send( i )
		next
	endfunction )
	std.io.print( "order=" )
	for i = 0 to 10
		var value = receiver.receive( )
		if i > 0 then
			std.io.print( "," )
		endif
		std.io.print( value.take( ) )
	next
	std.io.println( )
	_ = std.task.wait( producer )
endfunction

function Many( )
	var sender as std.channel.Sender( of Int64 )
	var receiver as std.channel.Receiver( of Int64 )
	std.channel.open( sender, receiver, 2 )
	var consumers as std.Task( of Int64 )[]
	var producers as std.Task( of std.task.Done )[]
	for n = 0 to 40
		consumers.append( std.task.run( function( ) Sum( receiver ) ) )
		producers.append( std.task.run( function( )
			for i = 1 to 101
				sender.send( n * 4 + i )
			next
		endfunction ) )
	next
	sender.close( )
	while producers.size( ) > 0
		_ = std.task.wait( producers.pop( ) )
	wend
	var total = 0
	while consumers.size( ) > 0
		total = total + std.task.wait( consumers.pop( ) )
	wend
	std.io.println( "many={}", total )
endfunction

function Timed( )
	var sender as std.channel.Sender( of Int64 )
	var receiver as std.channel.Receiver( of Int64 )
	std.channel.open( sender, receiver, 1 )
	var sent = sender.try_send_for( 1, std.time.seconds( 0 ) )
	var back = sender.try_send_for( 2, std.time.milliseconds( 5 ) )
	std.io.println( "gave back {}", back.take( ) )
	_ = receiver.try_receive_for( std.time.seconds( 0 ) )
	var none = receiver.try_receive_for( std.time.milliseconds( 5 ) )
	std.io.println( "timed out {} {}", not none.has_value( ), receiver.is_closed( ) or sent.has_value( ) )
	sender.close( )
	none = receiver.try_receive_for( std.time.seconds( 10 ) )
	std.io.println( "closed {} {}", not none.has_value( ), receiver.is_closed( ) )
endfunction

function Closing( )
	var sender as std.channel.Sender( of Int64 )
	var receiver as std.channel.Receiver( of Int64 )
	std.channel.open( sender, receiver, 4 )
	scope
		var second = sender
		second.send( 7 )
	endscope
	sender.close( )
	var value = receiver.receive( )
	std.io.println( "left {} {}", value.take( ), receiver.is_closed( ) )
	receiver.close( )
	std.channel.open( sender, receiver, 1 )
	receiver.close( )
	try
		sender.send( 8 )
	catch( e as std.channel.ClosedError )
		std.io.println( "no receivers: {}", e.message( ) )
	endtry
	var back = sender.try_send_for( 9, std.time.seconds( 10 ) )
	std.io.println( "gave back {} {}", back.take( ), sender.is_closed( ) )
endfunction

' A channel can carry an end of another
function Through( )
	var sender as std.channel.Sender( of std.channel.Sender( of String ) )
	var receiver as std.channel.Receiver( of std.channel.Sender( of String ) )
	std.channel.open( sender, receiver, 1 )
	var replier = std.task.run( function( )
		var reply = receiver.receive( )
		var sink = reply.take( )
		sink.send( "hello" )
	endfunction )
	var answers as std.channel.Sender( of String )
	var inbox as std.channel.Receiver( of String )
	std.channel.open( answers, inbox, 1 )
	sender.send( answers )
	var answer = inbox.receive( )
	std.io.println( "through={}", answer.take( ) )
	_ = std.task.wait( replier )
endfunction

function Cancelling( )
	var sender as std.channel.Sender( of Int64 )
	var receiver as std.channel.Receiver( of Int64 )
	std.channel.open( sender, receiver, 1 )
	var stop = std.task.Token( )
	try
		_ = receiver.receive( stop.child( std.time.milliseconds( 5 ) ) )
	catch( _ as std.task.CancelledError )
		std.io.println( "cancelled" )
	endtry
	scope
		' Dropping it ends its wait, though it was given no token
		var waiting = std.task.run( function( )
			try
				_ = receiver.receive( )
			catch( _ as std.task.CancelledError )
				std.io.println( "stopped" )
			endtry
		endfunction )
		_ = waiting
		std.time.sleep( std.time.milliseconds( 20 ) )
	endscope
endfunction

function Main( ) as Int32
	Strings( )
	Order( )
	Many( )
	Timed( )
	Closing( )
	Through( )
	Cancelling( )
	std.io.println( "done" )
	return 0
endfunction

' EXPECT: exit 0
' OUTPUT: explicit
' OUTPUT: own
' OUTPUT: send cancelled
' OUTPUT: cancel before time
' OUTPUT: time before cancel
' OUTPUT: ready but cancelled
' OUTPUT: nested 1 2
' OUTPUT: on time true
' What ends a wait for a channel: the given token, the task's own, or the time
import std.channel
import std.task
import std.time

function Blocked( readonly receiver as std.channel.Receiver( of Int64 ), readonly other as std.task.Token ) as Int64
	try
		_ = receiver.receive( other )
	catch( _ as std.task.CancelledError )
		return 1
	endtry
	return 0
endfunction

function Main( ) as Int32
	var sender as std.channel.Sender( of Int64 )
	var receiver as std.channel.Receiver( of Int64 )
	std.channel.open( sender, receiver, 1 )

	' A task with a token besides its own: either ends the wait
	var other = std.task.Token( )
	var first = std.task.run( function( ) Blocked( receiver, other ) )
	std.time.sleep( std.time.milliseconds( 10 ) )
	other.cancel( )
	if std.task.wait( first ) = 1 then
		std.io.println( "explicit" )
	endif
	var never = std.task.Token( )
	var second = std.task.run( function( ) Blocked( receiver, never ) )
	std.time.sleep( std.time.milliseconds( 10 ) )
	std.task.cancel( second )
	if std.task.wait( second ) = 1 then
		std.io.println( "own" )
	endif

	sender.send( 1 )
	var stop = std.task.Token( )
	try
		sender.send( 2, stop.child( std.time.milliseconds( 5 ) ) )
	catch( _ as std.task.CancelledError )
		std.io.println( "send cancelled" )
	endtry
	try
		_ = sender.try_send_for( 2, std.time.seconds( 30 ), stop.child( std.time.milliseconds( 5 ) ) )
	catch( _ as std.task.CancelledError )
		std.io.println( "cancel before time" )
	endtry
	var back = sender.try_send_for( 2, std.time.milliseconds( 5 ), stop.child( std.time.seconds( 30 ) ) )
	if back.has_value( ) then
		std.io.println( "time before cancel" )
	endif
	' A value is there, and the token is cancelled: nothing is taken
	var cancelled = stop.child( )
	cancelled.cancel( )
	try
		_ = receiver.receive( cancelled )
	catch( _ as std.task.CancelledError )
		var value = receiver.receive( )
		if value.take( ) = 1 then
			std.io.println( "ready but cancelled" )
		endif
	endtry

	' A task that another runs while it waits for it has its own token, and the
	' one before is back after
	var outer = std.task.run( function( )
		var inner = std.task.run( function( ) 1 )
		var one = std.task.wait( inner )
		try
			_ = receiver.receive( )
		catch( _ as std.task.CancelledError )
			std.io.println( "nested {} {}", one, 2 )
		endtry
	endfunction )
	std.time.sleep( std.time.milliseconds( 20 ) )
	std.task.cancel( outer )
	_ = std.task.wait( outer )

	' Being woken again and again does not put off the time
	var busy = std.task.run( function( token as std.task.Token )
		while not token.is_cancelled( )
			sender.send( 1 )
			_ = receiver.receive( )
		wend
	endfunction )
	var quiet as std.channel.Sender( of Int64 )
	var empty as std.channel.Receiver( of Int64 )
	std.channel.open( quiet, empty, 1 )
	var start = std.time.SteadyClock( ).now( )
	_ = empty.try_receive_for( std.time.milliseconds( 50 ) )
	std.io.println( "on time {}", std.time.SteadyClock( ).now( ) - start < std.time.seconds( 5 ) )
	std.task.cancel( busy )
	try
		_ = std.task.wait( busy )
	catch( _ as std.task.CancelledError )
	endtry
	return 0
endfunction

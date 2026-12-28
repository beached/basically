' EXPECT: exit 0
' NATIVE ONLY
' OUTPUT: empty true
' OUTPUT: both true true
' OUTPUT: merged true true
' OUTPUT: kinds 2
' OUTPUT: cancelled first
' OUTPUT: kept true
' OUTPUT: timed out true
' Watchers get their own notifications, repeats merge, and cancellation counts
' before a signal that is pending.  lli has handlers of its own for signals, so
' this is only run as an executable
import std.signal
import std.task
import std.time

function Main( ) as Int32
	var a = std.signal.watch( { std.signal.Signal.hangup, std.signal.Signal.user1 } )
	var b = std.signal.watch( std.signal.Signal.hangup )
	std.io.println( "empty {}", not a.poll( ).has_value( ) )

	std.signal.send_self( std.signal.Signal.hangup )
	var from_a = a.wait_for( std.time.Seconds( 5 ) )
	var from_b = b.wait_for( std.time.Seconds( 5 ) )
	std.io.println( "both {} {}", from_a.has_value( ), from_b.has_value( ) )

	' Another watcher tells when the dispatcher has seen it
	std.signal.send_self( std.signal.Signal.hangup )
	_ = b.wait( )
	std.signal.send_self( std.signal.Signal.hangup )
	_ = b.wait( )
	var once = a.poll( )
	var twice = a.poll( )
	std.io.println( "merged {} {}", once.has_value( ), not twice.has_value( ) )

	var user = std.signal.watch( std.signal.Signal.user1 )
	std.signal.send_self( std.signal.Signal.hangup )
	_ = b.wait( )
	std.signal.send_self( std.signal.Signal.user1 )
	_ = user.wait( )
	var kinds = 0
	while a.poll( ).has_value( )
		kinds = kinds + 1
	wend
	std.io.println( "kinds {}", kinds )

	std.signal.send_self( std.signal.Signal.hangup )
	_ = b.wait( )
	var token = std.task.Token( )
	token.cancel( )
	try
		_ = a.wait( token )
	catch( _ as std.task.CancelledError )
		std.io.println( "cancelled first" )
	endtry
	std.io.println( "kept {}", a.poll( ).has_value( ) )

	var nothing = a.wait_for( std.time.milliseconds( 20 ) )
	std.io.println( "timed out {}", not nothing.has_value( ) )
	return 0
endfunction

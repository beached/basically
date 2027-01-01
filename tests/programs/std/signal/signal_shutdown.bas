' EXPECT: exit 0
' NATIVE ONLY
' OUTPUT: running true
' OUTPUT: woke
' OUTPUT: stopped true true
' OUTPUT: again true
' OUTPUT: manual true
' A shutdown's first signal cancels its token and is its reason
import std.signal
import std.task
import std.time

function Main( ) as Int32
	var stop = std.signal.shutdown( std.signal.ShutdownPolicy.cooperative )
	var token = stop.token( )
	var seen = std.signal.watch( std.signal.Signal.interrupt )
	std.io.println( "running {}", not stop.is_cancelled( ) and not stop.reason( ).has_value( ) )

	std.signal.send_self( std.signal.Signal.terminate )
	try
		token.sleep( std.time.Seconds( 5 ) )
	catch( _ as std.task.CancelledError )
		std.io.println( "woke" )
	endtry
	var why = stop.reason( )
	std.io.println( "stopped {} {}", stop.is_cancelled( ), why.has_value( ) and why.take( ) = std.signal.Signal.terminate )

	std.signal.send_self( std.signal.Signal.interrupt )
	_ = seen.wait( )
	var still = stop.reason( )
	std.io.println( "again {}", still.has_value( ) and still.take( ) = std.signal.Signal.terminate )

	var other = std.signal.shutdown( )
	var its = other.token( )
	its.cancel( )
	std.io.println( "manual {}", other.is_cancelled( ) and not other.reason( ).has_value( ) )
	return 0
endfunction

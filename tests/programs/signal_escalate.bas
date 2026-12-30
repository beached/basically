' EXPECT: exit 130
' NATIVE ONLY
' OUTPUT: cancelled
' With the default policy, an interrupt after the first signal ends the process
import std.signal
import std.task
import std.time

function Main( ) as Int32
	var stop = std.signal.shutdown( )
	var token = stop.token( )
	std.signal.send_self( std.signal.Signal.terminate )
	try
		token.sleep( std.time.Seconds( 5 ) )
	catch( _ as std.task.CancelledError )
		std.io.println( "cancelled" )
	endtry
	std.signal.send_self( std.signal.Signal.interrupt )
	std.time.sleep( std.time.Seconds( 5 ) )
	return 0
endfunction

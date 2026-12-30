' EXPECT: exit 0
' NATIVE ONLY
' OUTPUT: ran
' OUTPUT: stopped 64
' Tasks that wait for a signal do not stop others from running, and end when
' their token is cancelled
import std.signal
import std.task

function Main( ) as Int32
	var stop = std.task.Token( )
	var waiting as std.Task( of Int64 )[]
	for n = 0 to 64
		var signals = std.signal.watch( std.signal.Signal.hangup )
		waiting.append( std.task.run( function( token as std.task.Token ) as Int64
			try
				_ = signals.wait( token )
			catch( _ as std.task.CancelledError )
				return 1
			endtry
			return 0
		endfunction, stop ) )
	next
	_ = std.task.wait( std.task.run( function( ) 1 ) )
	std.io.println( "ran" )
	stop.cancel( )
	var stopped = 0
	while waiting.size( ) > 0
		stopped = stopped + std.task.wait( waiting.pop( ) )
	wend
	std.io.println( "stopped {}", stopped )
	return 0
endfunction

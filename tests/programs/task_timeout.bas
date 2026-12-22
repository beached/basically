' EXPECT: exit 0
' OUTPUT: FALSE
' OUTPUT: TRUE
' OUTPUT: timeout
' OUTPUT: timeout
' OUTPUT: timeout
' OUTPUT: cancelled
' OUTPUT: threw é
' OUTPUT: in time
' Time limits together with waiting, dropping, detaching and errors
function Slow( token as std.task.Token ) as String
	token.Sleep( std.time.Seconds( 60 ) )
	return "slow"
endfunction
function Outcome( task as Task( of String ) ) as String
	var mine = task
	var result = ""
	try
		result = std.task.Wait( mine )
	catch( e as std.task.CancelledError )
		result = "cancelled"
	catch( e as std.task.TimeoutError )
		result = "timeout"
	catch( e as String )
		result = "threw " + e
	endtry
	return result
endfunction
function Limited( ms as Int64 ) as Task( of String )
	return std.task.Timeout( std.task.Run( Slow ), std.time.Milliseconds( ms ) )
endfunction
function Main( args as String[] ) as Int32
	' WaitFor on a Timeout, before and after its time
	var a = Limited( 40 )
	std.io.PrintLn( std.task.WaitFor( a, std.time.Milliseconds( 1 ) ) as String )
	std.io.PrintLn( std.task.WaitFor( a, std.time.Seconds( 60 ) ) as String )
	std.io.PrintLn( Outcome( a ) )
	' The earliest of two
	std.io.PrintLn( Outcome( std.task.Timeout( Limited( 5 ), std.time.Seconds( 60 ) ) ) )
	std.io.PrintLn( Outcome( std.task.Timeout( Limited( 60000 ), std.time.Milliseconds( 5 ) ) ) )
	' Dropped, detached and cancelled
	for i = 0 to 20
		var dropped = Limited( 60000 )
		std.task.Detach( Limited( 5 ) )
	next
	var c = Limited( 60000 )
	std.task.Cancel( c )
	std.io.PrintLn( Outcome( c ) )
	' The task's own error
	std.io.PrintLn( Outcome( std.task.Timeout( std.task.Run( function( ) as String
		if true then
			throw "é"
		endif
		return ""
	endfunction ), std.time.Seconds( 60 ) ) ) )
	' Done, but waited for after its time
	var quick = std.task.Timeout( std.task.Run( function( ) "in time" ), std.time.Milliseconds( 500 ) )
	std.time.Sleep( std.time.Milliseconds( 550 ) )
	std.io.PrintLn( Outcome( quick ) )
	return 0
endfunction

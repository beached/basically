import std.task

function Main( ) as Int32
	var task = std.task.run( function( ) 42 )
	std.io.dumpln( " ", std.task.wait( task ) )
	return 0
endfunction

' EXPECT: error it uses a task
const x = std.task.Wait( std.task.Run( function( ) 1 ) )
function Main( args as String[] ) as Int32
	return 0
endfunction

' EXPECT: error std.task.__TakesValue( F, T ), which is FALSE
' Work after a task takes its result
function Main( args as String[] ) as Int32
	var t = std.task.AndThen( std.task.Run( function( ) 1 ), function( ) 2 )
	return 0
endfunction

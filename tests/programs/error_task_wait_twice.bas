' EXPECT: error t is used again later, so it is not moved
function Main( args as String[] ) as Int32
	var t = std.task.Run( function( ) 1 )
	var a = std.task.Wait( t )
	var b = std.task.Wait( t )
	return 0
endfunction

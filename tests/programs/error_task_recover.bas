' EXPECT: error needs String is T, which is FALSE
' Recovering gives the same type
function Main( args as String[] ) as Int32
	var t = std.task.Recover( std.task.Run( function( ) 1 ), function( ) "text" )
	return 0
endfunction

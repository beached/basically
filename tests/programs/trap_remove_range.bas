' EXPECT: trap
' Removing past the end is a precondition violation
function Main( args as String[] ) as Int32
	var a = {1, 2, 3}
	a.remove( 1, 3 )
	return 0
endfunction

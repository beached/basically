' EXPECT: trap
' A negative index is a precondition violation
function Main( args as String[] ) as Int32
	var a = {1, 2, 3}
	var i = -1
	a[i] = 0
	return 0
endfunction

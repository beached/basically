' EXPECT: trap
' A negative number of elements is a precondition violation
function Main( args as String[] ) as Int32
	var n = -2
	var a = Int32[n]
	return 0
endfunction

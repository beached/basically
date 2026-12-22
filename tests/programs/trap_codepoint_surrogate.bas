' EXPECT: trap
' A surrogate is not a Unicode scalar value, so it is not a CodePoint
function Main( args as String[] ) as Int32
	var n = &HD800
	var cp = n as CodePoint
	return 0
endfunction

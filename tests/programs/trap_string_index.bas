' EXPECT: trap
' A string of 3 units and 1 Char has no element 1
function Main( args as String[] ) as Int32
	var s = "€"
	var c = s[1]
	return 0
endfunction

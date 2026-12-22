' EXPECT: trap
' -129 does not fit an Int8, which AS checks when the program runs
function Main( args as String[] ) as Int32
	var a = -129 as Int8
	return 0
endfunction

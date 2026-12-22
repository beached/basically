' EXPECT: trap
' An index past the last element is a precondition violation
function Main( args as String[] ) as Int32
	var a = {1, 2, 3}
	return a[3] as Int32
endfunction

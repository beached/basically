' EXPECT: trap
' pop() on an empty array is a precondition violation
function Main( args as String[] ) as Int32
	var a as Int32[]
	return a.pop( )
endfunction

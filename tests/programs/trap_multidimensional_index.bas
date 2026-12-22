' EXPECT: trap
' In range of the elements, but not of its dimension
function Main( args as String[] ) as Int32
	var m = Int64[3, 4]
	return m[0, 3 + m.Size( 1 ) / 4] as Int32
endfunction

' EXPECT: error A payload is reached with switch or is
variant V
	Text as String
	Number as Int64
	Empty
endvariant

function Main( ) as Int32
	var v = V.Number( 1 )
	return v.Number as Int32
endfunction

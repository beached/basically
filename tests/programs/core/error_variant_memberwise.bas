' EXPECT: error A variant is made by naming an alternative
variant V
	Text as String
	Number as Int64
	Empty
endvariant

function Main( ) as Int32
	var v = V( "a" )
	std.io.println( "{}", v is V.Empty )
	return 0
endfunction

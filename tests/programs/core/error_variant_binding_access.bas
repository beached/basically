' EXPECT: error Cannot access v while mutable payload binding s is active
variant V
	Text as String
	Number as Int64
	Empty
endvariant

function Main( ) as Int32
	var v = V.Text( "a" )
	if v is V.Text( s mutable ) then
		var other = v
		s = "b"
		std.io.println( "{}", other is V.Empty )
	endif
	return 0
endfunction

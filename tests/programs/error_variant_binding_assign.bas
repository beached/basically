' EXPECT: error Cannot change v while payload binding s is active
variant V
	Text as String
	Number as Int64
	Empty
endvariant

function Main( ) as Int32
	var v = V.Text( "a" )
	switch v
	case V.Text( s )
		v = V.Empty
		std.io.println( s )
	default
		return 1
	endswitch
	return 0
endfunction

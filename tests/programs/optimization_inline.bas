' EXPECT: exit 0
' OUTPUT: 42

function Add( a as Int64, b as Int64 ) as Int64
	return a + b
endfunction

function Main( ) as Int32
	var r = std.optimization.inline( Add( 19, 23 ) )
	std.io.println( "{}", r )
	return 0
endfunction

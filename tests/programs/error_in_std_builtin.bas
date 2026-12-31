' EXPECT: error as_bytes is in std: write std.as_bytes
function Main( _ as String[] ) as Int32
	var a = 1
	_ = as_bytes( a ).size( )
	return 0
endfunction

' EXPECT: error Cannot access values while mutable view w is active
function Main( _ as String[] ) as Int32
	var values = Int64[32]
	var w = values.mutable_view( 8, 16 )
	var sub = w.mutable_view( 2, 4 )
	std.io.println( values[10] )
	std.io.println( sub[0] )
	return 0
endfunction

' EXPECT: error Cannot access sub while mutable view deeper is active
function Main( _ as String[] ) as Int32
	var values = Int64[8]
	var other = Int64[8]
	var x = other.mutable_view( )
	var w = values.mutable_view( )
	var sub = w.mutable_view( 2, 4 )
	var deeper = sub.mutable_view( 1, 2 )
	sub[0] = 1
	deeper[0] = 2
	std.io.println( x[0] )
	return 0
endfunction

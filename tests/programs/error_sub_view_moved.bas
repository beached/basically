' EXPECT: error Cannot access w while mutable view sub is active
function Main( _ as String[] ) as Int32
	var values = Int64[8]
	var other = Int64[8]
	var x = other.mutable_view( )
	var w = values.mutable_view( )
	var sub = w.mutable_view( 2, 2 )
	var w2 = w
	sub[0] = 1
	std.io.println( x[0] )
	return 0
endfunction

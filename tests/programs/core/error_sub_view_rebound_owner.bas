' EXPECT: error Cannot access values while mutable view x is active
function Main( _ as String[] ) as Int32
	var values = Int64[8]
	var other = Int64[8]
	var x = other.mutable_view( )
	scope
		var w = values.mutable_view( )
		x = w.mutable_view( 2, 2 )
	endscope
	values.append( 1 )
	std.io.println( x[0] )
	return 0
endfunction

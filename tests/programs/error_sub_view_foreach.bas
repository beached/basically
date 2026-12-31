' EXPECT: error Cannot access w while mutable view v is active
function Main( _ as String[] ) as Int32
	var values = Int64[8]
	var other = Int64[8]
	var x = other.mutable_view( )
	var w = values.mutable_view( )
	foreach v in w.mutable_view( 2, 2 )
		w[0] = v
	next
	std.io.println( x[0] )
	return 0
endfunction

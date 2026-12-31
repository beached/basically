' EXPECT: error View x cannot refer to inner, which ends before it
function Main( _ as String[] ) as Int32
	var values = Int64[8]
	var other = Int64[8]
	var x = other.mutable_view( )
	scope
		var inner = Int64[8]
		var w = inner.mutable_view( )
		x = w.mutable_view( 2, 2 )
	endscope
	std.io.println( x[0] )
	return 0
endfunction

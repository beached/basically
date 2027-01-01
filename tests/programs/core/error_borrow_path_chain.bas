' EXPECT: error Cannot access values while mutable view w is active
' ERROR: w views values:
' ERROR: var w = values.mutable_view( )
' ERROR: error_borrow_path_chain.bas:9
function Main( _ as String[] ) as Int32
	var values = Int64[8]
	var w = values.mutable_view( )
	var sub = w.mutable_view( 2, 4 )
	std.io.println( values[0] )
	sub[0] = 1
	return 0
endfunction

' EXPECT: error Function is in std: write std.Function
function Main( _ as String[] ) as Int32
	var v as Function( of Int64 )
	_ = v
	return 0
endfunction

' EXPECT: error Only std.Function takes a signature
function Main( ) as Int32
	var f as Optional( of function( Int32 ) )
	_ = f
	return 0
endfunction

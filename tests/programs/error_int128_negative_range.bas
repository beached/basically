' EXPECT: error The literal does not fit in Int128
function Main( ) as Int32
	var x = Int128( -170141183460469231731687303715884105729 )
	_ = x
	return 0
endfunction

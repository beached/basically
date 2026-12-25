' EXPECT: error Integer literal is too big
function Main( ) as Int32
	var x = UInt128( 340282366920938463463374607431768211456 )
	_ = x
	return 0
endfunction

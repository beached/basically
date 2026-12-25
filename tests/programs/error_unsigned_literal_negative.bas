' EXPECT: error A negative literal cannot be a UInt64
function Main( ) as Int32
	var x = -128u
	_ = x
	return 0
endfunction

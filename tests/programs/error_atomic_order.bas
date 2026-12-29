' EXPECT: error ENUM __LoadOrder has no value release
' FLAGS: --allow-reserved
unsafe function Main( ) as Int32
	var value = 0
	_ = __AtomicLoad( value, __LoadOrder.release )
	return 0
endfunction

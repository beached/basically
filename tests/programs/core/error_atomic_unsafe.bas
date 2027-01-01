' EXPECT: error Calling __AtomicLoad is an unsafe operation
' FLAGS: --allow-reserved
function Main( ) as Int32
	var value = 0
	_ = __AtomicLoad( value, __LoadOrder.relaxed )
	return 0
endfunction

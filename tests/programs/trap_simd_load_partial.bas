' EXPECT: trap lanes.count

function Main( ) as Int32
	var a = UInt8[32]
	var v = std.simd.load_partial( std.simd.UInt8x16, a, 0, 17 )
	return v[0] as Int32
endfunction

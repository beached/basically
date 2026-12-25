' EXPECT: exit 0
' OUTPUT: OK
' Tests for std.simd.swizzle (dynamic byte table lookup)

function Main( ) as Int32
	' 16-lane UInt8x16 with in-range, repeated, out-of-range (16..127 and >= 128)
	var table = std.simd.UInt8x16( 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20, 21, 22, 23, 24, 25 )
	var idx = std.simd.UInt8x16( 15, 0, 1, 1, 16, 17, 127, 128, 255, 7, 8, 2, 3, 14, 5, 100 )
	var out = std.simd.swizzle( table, idx )
	var expected = std.simd.UInt8x16( 25, 10, 11, 11, 0, 0, 0, 0, 0, 17, 18, 12, 13, 24, 15, 0 )
	if not std.simd.all( out = expected ) then
		std.io.println( "FAIL u8x16: {} vs {}", out, expected )
		return 1
	endif

	' Runtime-computed indices (prevent constant folding)
	var dyn_idx as std.simd.UInt8x16
	var i = 0
	while i < 16
		dyn_idx[i] = ( ( i * 3 ) % 20 ) as UInt8
		i += 1
	wend
	var dyn_out = std.simd.swizzle( table, dyn_idx )
	i = 0
	while i < 16
		var k = ( i * 3 ) % 20
		var want = 0 as UInt8
		if k < 16 then
			want = ( 10 + k ) as UInt8
		endif
		if dyn_out[i] <> want then
			std.io.println( "FAIL dyn[{}]: {} vs {}", i, dyn_out[i], want )
			return 2
		endif
		i += 1
	wend

	' Int8x16 table with negative bytes
	var signed_table = std.simd.Int8x16( -1, -2, -3, -4, 5, 6, 7, 8, -9, -10, 11, 12, -13, 14, -15, 16 )
	var s_idx = std.simd.UInt8x16( 0, 15, 8, 16, 200, 1, 2, 3, 4, 5, 6, 7, 12, 13, 14, 99 )
	var s_out = std.simd.swizzle( signed_table, s_idx )
	var s_exp = std.simd.Int8x16( -1, 16, -9, 0, 0, -2, -3, -4, 5, 6, 7, 8, -13, 14, -15, 0 )
	if not std.simd.all( s_out = s_exp ) then
		std.io.println( "FAIL i8x16: {} vs {}", s_out, s_exp )
		return 3
	endif

	' Non-16 width (portable fallback: UInt8x8)
	var t8 = std.simd.UInt8x8( 100, 101, 102, 103, 104, 105, 106, 107 )
	var i8 = std.simd.UInt8x8( 7, 0, 8, 255, 3, 3, 2, 1 )
	var o8 = std.simd.swizzle( t8, i8 )
	var e8 = std.simd.UInt8x8( 107, 100, 0, 0, 103, 103, 102, 101 )
	if not std.simd.all( o8 = e8 ) then
		std.io.println( "FAIL u8x8: {} vs {}", o8, e8 )
		return 4
	endif

	std.io.println( "OK" )
	return 0
endfunction

' EXPECT: exit 0
' OUTPUT: OK
' Comprehensive tests for JSON-oriented std.simd operations

import std.char8_view

alias simd = std.simd

function TestSwizzleWide( ) as Boolean
	' 32-lane swizzle (AVX2 / NEON tbl2 / fallback)
	var t32 as simd.UInt8x32
	var i32 as simd.UInt8x32
	for k = 0 to 32
		t32[k] = ( 100 + k ) as UInt8
		i32[k] = ( ( k * 7 ) % 40 ) as UInt8
	next
	var r32 = simd.swizzle( t32, i32 )
	for k = 0 to 32
		var idx = ( k * 7 ) % 40
		var want = 0 as UInt8
		if idx < 32 then
			want = ( 100 + idx ) as UInt8
		endif
		if r32[k] <> want then
			std.io.println( "FAIL swizzle32[{}]: {} vs {}", k, r32[k], want )
			return false
		endif
	next

	' 64-lane swizzle (AVX-512BW / NEON tbl4 / fallback)
	var t64 as simd.UInt8x64
	var i64 as simd.UInt8x64
	for k = 0 to 64
		t64[k] = ( 150 + k ) as UInt8
		i64[k] = ( ( k * 11 ) % 72 ) as UInt8
	next
	var r64 = simd.swizzle( t64, i64 )
	for k = 0 to 64
		var idx = ( k * 11 ) % 72
		var want = 0 as UInt8
		if idx < 64 then
			want = ( 150 + idx ) as UInt8
		endif
		if r64[k] <> want then
			std.io.println( "FAIL swizzle64[{}]: {} vs {}", k, r64[k], want )
			return false
		endif
	next
	return true
endfunction

function TestLookup16( ) as Boolean
	' JSON structural classifier table from daw_json_lexer_cursor.h:
	' low nibble -> ':', '{', ',', '}' (at 10, 11, 12, 13)
	var table = simd.UInt8x16( 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 58, 123, 44, 125, 0, 0 )
	var json = "{\"a\":[1,2],\"b\":true}            {\"x\":[3,4],\"y\":null}            "
	var cv = json.char8_view( )

	' 16-byte lookup16 from Char8View
	var v16 = simd.UInt8x16( cv, 0 )
	var m16 = simd.bits( simd.lookup16( table, v16 ) = ( v16 | ( 32 as UInt8 ) ) )
	' Positions in `{"a":[1,2],"b":t`: 0='{', 4=':', 5='[', 7=',', 9=']', 10=',', 14=':'
	var want16 = ( 1u << 0u ) | ( 1u << 4u ) | ( 1u << 5u ) | ( 1u << 7u ) | ( 1u << 9u ) | ( 1u << 10u ) | ( 1u << 14u )
	if m16 <> want16 then
		std.io.println( "FAIL lookup16(16): {:x} vs {:x}", m16, want16 )
		return false
	endif

	' 32-byte and 64-byte lookup16
	var v32 = simd.UInt8x32( cv, 0 )
	var m32 = simd.bits( simd.lookup16( table, v32 ) = ( v32 | ( 32 as UInt8 ) ) )
	var want32 = want16 | ( 1u << 19u )
	if m32 <> want32 then
		std.io.println( "FAIL lookup16(32): {:x} vs {:x}", m32, want32 )
		return false
	endif

	var v64 = simd.UInt8x64( cv, 0 )
	var m64 = simd.bits( simd.lookup16( table, v64 ) = ( v64 | ( 32 as UInt8 ) ) )
	var want64 = want32 | ( want32 << 32u )
	if m64 <> want64 then
		std.io.println( "FAIL lookup16(64): {:x} vs {:x}", m64, want64 )
		return false
	endif
	return true
endfunction

function TestMasksAndBits( ) as Boolean
	var pattern = &H8000_1234_5678_9ABCu
	var m64 = simd.from_bits( simd.Booleanx64, pattern )
	if simd.bits( m64 ) <> pattern then
		std.io.println( "FAIL from_bits(64): {:x} vs {:x}", simd.bits( m64 ), pattern )
		return false
	endif
	var m32_lo = simd.from_bits( simd.Booleanx32, pattern )
	var m32_hi = simd.from_bits( simd.Booleanx32, pattern >> 32u )
	if simd.pack_bits( m32_lo, m32_hi ) <> pattern then
		std.io.println( "FAIL pack_bits(2): {:x} vs {:x}", simd.pack_bits( m32_lo, m32_hi ), pattern )
		return false
	endif
	var m16_0 = simd.from_bits( simd.Booleanx16, pattern )
	var m16_1 = simd.from_bits( simd.Booleanx16, pattern >> 16u )
	var m16_2 = simd.from_bits( simd.Booleanx16, pattern >> 32u )
	var m16_3 = simd.from_bits( simd.Booleanx16, pattern >> 48u )
	if simd.pack_bits( m16_0, m16_1, m16_2, m16_3 ) <> pattern then
		std.io.println( "FAIL pack_bits(4): {:x} vs {:x}", simd.pack_bits( m16_0, m16_1, m16_2, m16_3 ), pattern )
		return false
	endif

	' is_zero
	var z = simd.UInt8x32( 0 )
	if not simd.is_zero( z ) then
		std.io.println( "FAIL is_zero(0)" )
		return false
	endif
	z[31] = 1 as UInt8
	if simd.is_zero( z ) then
		std.io.println( "FAIL is_zero(nonzero)" )
		return false
	endif

	' prefix_xor: quotes at bit 1 and bit 5 -> bits 1,2,3,4 set (&H1E)
	var quotes = ( 1u << 1u ) | ( 1u << 5u ) | ( 1u << 60u ) | ( 1u << 63u )
	var expected_px = &H7000_0000_0000_001Eu
	if simd.prefix_xor( quotes ) <> expected_px then
		std.io.println( "FAIL prefix_xor: {:x} vs {:x}", simd.prefix_xor( quotes ), expected_px )
		return false
	endif

	' compress_bits (scalar + mask overloads)
	var compressed = simd.compress_bits( &B10110100u, &B11010101u )
	' Selected bits of 10110100 at positions 0,2,4,6,7 -> bits are 0,1,1,0,1 -> 10110 = 22
	if compressed <> 22u then
		std.io.println( "FAIL compress_bits: {}", compressed )
		return false
	endif
	var mv1 = simd.from_bits( simd.Booleanx16, &B10110100u )
	var mv2 = simd.from_bits( simd.Booleanx16, &B11010101u )
	if simd.compress_bits( mv1, mv2 ) <> 22u or simd.compress_bits( mv1, &B11010101u ) <> 22u then
		std.io.println( "FAIL compress_bits(mask)" )
		return false
	endif

	' flatten_bits / flatten_bits_dense / flatten_mask
	var out = UInt32[80]
	var mask = ( 1u << 0u ) | ( 1u << 3u ) | ( 1u << 17u ) | ( 1u << 63u )
	var cnt = simd.flatten_bits( mask, 1000 as UInt32, out, 4 )
	if cnt <> 4 or out[4] <> 1000u or out[5] <> 1003u or out[6] <> 1017u or out[7] <> 1063u then
		std.io.println( "FAIL flatten_bits: cnt={} vals={},{},{},{}", cnt, out[4], out[5], out[6], out[7] )
		return false
	endif
	var dense_cnt = simd.flatten_bits_dense( mask, 2000 as UInt32, out, 0 )
	if dense_cnt <> 4 or out[0] <> 2000u or out[1] <> 2003u or out[2] <> 2017u or out[3] <> 2063u then
		std.io.println( "FAIL flatten_bits_dense" )
		return false
	endif
	var m_out = UInt8[16]
	var m_cnt = simd.flatten_mask( mask, m_out, 2 )
	if m_cnt <> 4 or m_out[2] <> 0 or m_out[3] <> 3 or m_out[4] <> 17 or m_out[5] <> 63 then
		std.io.println( "FAIL flatten_mask" )
		return false
	endif
	return true
endfunction

function TestDigitsAndLoads( ) as Boolean
	' 16-digit SIMD parse using mul_add_pairs + pack_saturated (daw_json_simd_digits.h)
	var text = "1234567890123456"
	var cv = text.char8_view( )
	var digits = simd.UInt8x16( cv, 0 ).sub_wrapped( 48 as UInt8 )
	if not simd.is_zero( digits.sub_saturated( 9 as UInt8 ) ) then
		std.io.println( "FAIL digit check" )
		return false
	endif
	var w8 = simd.UInt8x16( 10, 1, 10, 1, 10, 1, 10, 1, 10, 1, 10, 1, 10, 1, 10, 1 )
	var w16_100 = simd.UInt16x8( 100, 1, 100, 1, 100, 1, 100, 1 )
	var w16_10000 = simd.UInt16x8( 10000, 1, 10000, 1, 10000, 1, 10000, 1 )
	var pairs = simd.mul_add_pairs( digits, w8 )
	var quads = simd.mul_add_pairs( pairs, w16_100 )
	var eights = simd.mul_add_pairs( simd.pack_saturated( quads, quads ), w16_10000 )
	var lo64 = std.bit_cast( simd.UInt64x2, eights )[0]
	var parsed = ( lo64 & &HFFFF_FFFFu ) * 100_000_000u + ( lo64 >> 32u )
	if parsed <> 1234567890123456u then
		std.io.println( "FAIL 16-digit parse: {}", parsed )
		return false
	endif

	' load_low for 8-digit parse
	var low8 = simd.load_low( simd.UInt8x16, cv, 8 )
	var d8 = low8.sub_wrapped( 48 as UInt8 )
	var p8 = simd.mul_add_pairs( d8, w8 )
	var q8 = simd.mul_add_pairs( p8, w16_100 )
	var e8 = simd.mul_add_pairs( simd.pack_saturated( q8, q8 ), w16_10000 )
	if e8[0] <> ( 90123456 as UInt32 ) then
		std.io.println( "FAIL 8-digit load_low parse: {}", e8[0] )
		return false
	endif

	' load_partial (tail < lanes, 0 lanes, full lanes)
	var partial = simd.load_partial( simd.UInt8x16, cv, 11, 5 )
	var want_p = simd.UInt8x16( 50, 51, 52, 53, 54, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 )
	if not simd.all( partial = want_p ) then
		std.io.println( "FAIL load_partial(5): {}", partial )
		return false
	endif
	var empty_p = simd.load_partial( simd.UInt8x16, cv, 16, 0 )
	if not simd.is_zero( empty_p ) then
		std.io.println( "FAIL load_partial(0)" )
		return false
	endif
	var full_p = simd.load_partial( simd.UInt8x16, cv, 0, 16 )
	if not simd.all( full_p = simd.UInt8x16( cv, 0 ) ) then
		std.io.println( "FAIL load_partial(16)" )
		return false
	endif

	' store into Char8[] and Byte[] and MutableView( of Char8[] )
	var cbuf = Char8[20]
	simd.store( full_p, cbuf, 2 )
	var bbuf = Byte[20]
	simd.store( full_p, bbuf, 1 )
	scope
		var cmv = cbuf.mutable_view( )
		simd.store( full_p, cmv, 4 )
	endscope
	if cbuf[2] <> ( 49 as Char8 ) or cbuf[4] <> ( 49 as Char8 ) or ( bbuf[1] as UInt8 ) <> ( 49 as UInt8 ) then
		std.io.println( "FAIL store Char8/Byte/MutableView" )
		return false
	endif

	' native_byte_lanes sanity
	var nl = simd.native_byte_lanes( )
	if nl <> 16 and nl <> 32 and nl <> 64 then
		std.io.println( "FAIL native_byte_lanes: {}", nl )
		return false
	endif

	' mul_high (vpmulhuw / vpmulhw): (a * b) >> 16
	var mh_a = simd.UInt16x8( 1000, 9999, 65535, 0, 12345, 50000, 32768, 7 )
	var mh_b = simd.UInt16x8( 6554, 6554, 65535, 6554, 5243, 6554, 2, 6554 )
	var mh = simd.mul_high( mh_a, mh_b )
	var mh_want = simd.UInt16x8( 100, 999, 65534, 0, 987, 5000, 1, 0 )
	if not simd.all( mh = mh_want ) then
		std.io.println( "FAIL mul_high: {} vs {}", mh, mh_want )
		return false
	endif
	return true
endfunction

function Main( ) as Int32
	if not TestSwizzleWide( ) then
		return 1
	endif
	if not TestLookup16( ) then
		return 2
	endif
	if not TestMasksAndBits( ) then
		return 3
	endif
	if not TestDigitsAndLoads( ) then
		return 4
	endif
	std.io.println( "OK" )
	return 0
endfunction

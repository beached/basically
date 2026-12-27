' EXPECT: exit 0
' OUTPUT: ok
import std.bitset
import std.char8_view

function Assert( cond as Boolean, msg as String )
	if not cond then
		std.io.println( "FAIL: {}", msg )
		precondition_violation( msg )
	endif
endfunction

function CountOnesViaView( v as std.BitView ) as Int64
	return v.count_ones( )
endfunction

function SetLow16ViaMutableView( mav as MutableView( of UInt32[] ) )
	var mbv = std.MutableBitView( mav )
	mbv.set_field( 0, 16, &H1234u )
endfunction

function TestScalarAndArraySources( )
	' Individual scalars
	var u64 = &H0123456789ABCDEFu
	scope
		var bv = std.BitView( u64 )
		Assert( bv.size( ) = 64, "u64 view size" )
		Assert( bv.get_field( 0, 16 ) = &HCDEFu, "u64 low 16" )
		Assert( CountOnesViaView( bv ) = u64.count_ones( ), "u64 count_ones" )
	endscope

	var i32 = -1 as Int32
	scope
		var bv = std.BitView( i32 )
		Assert( bv.size( ) = 32 and bv.all( ), "i32 -1 all ones" )
	endscope

	var u128 = 1 as UInt128
	scope
		var mv = std.MutableBitView( u128 )
		Assert( mv.size( ) = 128, "u128 view size" )
		mv[127] = true
		Assert( mv.count_ones( ) = 2, "u128 mutate" )
	endscope
	Assert( u128.count_ones( ) = 2, "u128 mutated through view" )

	var b = &HA5 as UInt8 as Byte
	scope
		var mv = std.MutableBitView( b )
		Assert( mv.size( ) = 8 and mv.count_ones( ) = 4, "Byte view" )
		mv.flip( )
	endscope
	Assert( ( b as UInt8 ) = &H5A, "Byte flipped through view" )

	var ch = 65 as Char8
	scope
		var mv = std.MutableBitView( ch )
		Assert( mv.size( ) = 8, "Char8 view" )
		mv[5] = true
	endscope
	Assert( ( ch as UInt8 ) = 97, "Char8 mutated 'A' -> 'a'" )

	' std.Bitset( of T )
	var fbs = std.Bitset( of UInt16 )( &H0F0Fu )
	scope
		var mv = std.MutableBitView( fbs, 4, 8 )
		Assert( mv.size( ) = 8 and mv.get_field( 0, 8 ) = &HF0u, "Bitset slice view" )
		mv.set( )
	endscope
	Assert( fbs.bits( ) = &H0FFFu, "Bitset mutated in slice only" )

	' Fixed array and dynamic array (including CoW literal)
	var fixed = { &HFF00u as UInt16, &H00FFu as UInt16 } as UInt16[const 2]
	scope
		var bv = std.BitView( fixed )
		Assert( bv.size( ) = 32 and bv.count_ones( ) = 16, "fixed array view" )
	endscope

	var cow = { &H55 as UInt8 as Byte, &HAA as UInt8 as Byte }
	scope
		var mv = std.MutableBitView( cow )
		mv.reverse_bytes( )
	endscope
	Assert( ( cow[0] as UInt8 ) = &HAA and ( cow[1] as UInt8 ) = &H55, "CoW array mutated" )

	' View( of T[] ) and MutableView( of T[] ) and Char8View
	var arr = { &H11223344u as UInt32, &H55667788u as UInt32 }
	scope
		var av = arr.view( )
		var bv = std.BitView( av, 8, 24 )
		Assert( bv.size( ) = 24 and bv.get_field( 0, 24 ) = &H112233u, "View( of UInt32[] ) -> BitView" )
	endscope
	scope
		var mav = arr.mutable_view( 1, 1 )
		SetLow16ViaMutableView( mav )
	endscope
	Assert( arr[1] = &H55661234u, "MutableView -> MutableBitView" )

	var s = "AB"
	scope
		var cv = s.char8_view( )
		var bv = std.BitView( cv )
		Assert( bv.size( ) = 16 and bv.get_field( 0, 8 ) = 65u and bv.get_field( 8, 8 ) = 66u, "Char8View -> BitView" )
	endscope
endfunction

function TestUnalignedOffsetsAndIsolation( )
	' Guard bits around [start, start + count) must NEVER be clobbered!
	var buf = { &HAAAAAAAAAAAAAAAAu, &HAAAAAAAAAAAAAAAAu, &HAAAAAAAAAAAAAAAAu }
	scope
		' Start at bit 5 (unaligned!), length 73 bits (crosses 2 word boundaries!)
		var mv = std.MutableBitView( buf, 5, 73 )
		Assert( mv.size( ) = 73, "unaligned size" )
		mv.set( )
		Assert( mv.all( ) and mv.count_ones( ) = 73, "unaligned set all" )
		mv.reset( )
		Assert( mv.none( ) and mv.count_zeros( ) = 73, "unaligned reset all" )

		mv.set_bits( 0, 1, 2, 30, 63, 64, 72 )
		Assert( mv.count_ones( ) = 7, "unaligned set_bits" )
		Assert( mv.find_first_one( ).value( ) = 0, "unaligned find_first_one" )
		Assert( mv.find_last_one( ).value( ) = 72, "unaligned find_last_one" )
		Assert( mv.find_run_of_ones( 3 ).value( ) = 0, "unaligned run of 3" )
		Assert( mv.select_one( 4 ).value( ) = 63, "unaligned select_one" )
		Assert( mv.rank_ones( 64 ) = 5, "unaligned rank_ones" )

		' Explicit downgrade to read-only BitView + sub_view slicing
		var copy as std.DynamicBitset
		scope
			var ro = std.BitView( mv )
			copy = std.DynamicBitset( ro )
			Assert( ro.compare( copy ) = 0 and ro.hash( ) = copy.hash( ), "downgrade eq/hash" )
			var ro_sub = ro.sub_view( 2, 10 )
			Assert( ro_sub.size( ) = 10 and ro_sub.front( ) = true, "ro sub_view" )
			Assert( ro_sub.pop_front( ) = true and ro_sub.size( ) = 9, "ro pop_front" )
		endscope
		Assert( copy.size( ) = 73 and copy.count_ones( ) = 7, "DynamicBitset from unaligned BitView" )

		' Reverse, rotate, shift, copy_from on unaligned view
		mv.reverse( )
		mv.reverse( )
		Assert( mv.compare( copy ) = 0, "unaligned reverse roundtrip" )
		mv.rotate_left( 19 )
		mv.rotate_right( 19 )
		Assert( mv.compare( copy ) = 0, "unaligned rotate roundtrip" )

		' MutableBitView rebinding via sub_view
		mv = mv.sub_view( 2, 10 )
		Assert( mv.size( ) = 10 and mv.front( ) = true, "mv sub_view rebind" )
		Assert( mv.pop_front( ) = true and mv.size( ) = 9, "mv pop_front" )
	endscope

	' Verify guard bits BEFORE bit 5 and AFTER bit 77 (5+73-1) are untouched (still 0xAA pattern)!
	var full = std.BitView( buf )
	for i = 0 to 5
		var expected = ( i & 1 ) = 1
		Assert( full[i] = expected, "guard bit before slice clobbered" )
	next
	for i = 78 to 192
		var expected = ( i & 1 ) = 1
		Assert( full[i] = expected, "guard bit after slice clobbered" )
	next
endfunction

function TestSwapAndCopyUnaligned( )
	var a = std.DynamicBitset( 100, false )
	var b = std.DynamicBitset( 100, true )
	a.set_bits( 3, 7, 15, 40, 70 )
	scope
		var ma = std.MutableBitView( a, 3, 71 )
		var mb = std.MutableBitView( b, 11, 71 )
		var orig_a = std.DynamicBitset( ma )
		var orig_b = std.DynamicBitset( mb )
		ma.swap_ranges( mb )
		Assert( ma.compare( orig_b ) = 0 and mb.compare( orig_a ) = 0, "swap_ranges unaligned" )
		mb.copy_from( orig_b )
		Assert( mb.compare( orig_b ) = 0, "copy_from unaligned" )
	endscope
endfunction

function Main( ) as Int32
	TestScalarAndArraySources( )
	TestUnalignedOffsetsAndIsolation( )
	TestSwapAndCopyUnaligned( )
	std.io.println( "ok" )
	return 0
endfunction

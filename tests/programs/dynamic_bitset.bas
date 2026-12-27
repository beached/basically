' EXPECT: exit 0
' OUTPUT: ok
import std.bitset
import std.hash_map

function Assert( cond as Boolean, msg as String )
	if not cond then
		std.io.println( "FAIL: {}", msg )
		precondition_violation( msg )
	endif
endfunction

function TestBasicAndResize( )
	var empty as std.DynamicBitset
	Assert( empty.size( ) = 0, "empty size" )
	Assert( empty.is_empty( ), "empty is_empty" )
	Assert( empty.none( ), "empty none" )
	Assert( not empty.any( ), "empty any" )
	Assert( empty.all( ), "empty all" )
	Assert( empty.count( ) = 0, "empty count" )
	Assert( empty as String = "", "empty string" )

	var bs = std.DynamicBitset( 70, true )
	Assert( bs.size( ) = 70, "init size 70" )
	Assert( bs.count( ) = 70, "init count 70" )
	Assert( bs.all( ), "init all true" )
	Assert( bs.any( ), "init any true" )
	Assert( not bs.none( ), "init not none" )
	Assert( bs.count_zeros( ) = 0, "init zeros 0" )

	bs.resize( 65, false )
	Assert( bs.size( ) = 65, "shrink size 65" )
	Assert( bs.count( ) = 65, "shrink tail masked" )
	Assert( bs.all( ), "shrink still all" )

	bs.resize( 130, false )
	Assert( bs.size( ) = 130, "grow false size 130" )
	Assert( bs.count( ) = 65, "grow false count 65" )
	Assert( not bs.all( ), "grow false not all" )

	bs.resize( 140, true )
	Assert( bs.size( ) = 140, "grow true size 140" )
	Assert( bs.count( ) = 75, "grow true count 75" )
	Assert( not bs[129], "bit 129 false" )
	Assert( bs[130], "bit 130 true" )
	Assert( bs[139], "bit 139 true" )

	bs.clear( )
	Assert( bs.is_empty( ), "clear empty" )
	bs.reserve( 200 )
	Assert( bs.is_empty( ), "reserve keeps size 0" )
endfunction

function TestSequenceAndString( )
	var bs = std.DynamicBitset( "1011001" )
	Assert( bs.size( ) = 7, "str size" )
	Assert( bs as String = "1011001", "str roundtrip LSB-first" )
	Assert( bs[0] and not bs[1] and bs[2] and bs[3] and not bs[4] and not bs[5] and bs[6], "str bits" )
	Assert( bs.front( ) = true and bs.back( ) = true, "front/back" )

	bs.append( false )
	bs.append( true )
	Assert( bs as String = "101100101", "append" )
	Assert( bs.pop( ) = true, "pop true" )
	Assert( bs.pop( ) = false, "pop false" )
	Assert( bs as String = "1011001", "after pop" )

	bs.insert( 2, false )
	Assert( bs as String = "10011001", "insert" )
	bs.remove( 2, 2 )
	Assert( bs as String = "101001", "remove" )

	var suffix = std.DynamicBitset( "110" )
	bs.append_bits( suffix )
	Assert( bs as String = "101001110", "append_bits" )
	bs.append_field( 4, &HB as UInt64 )
	Assert( bs as String = "1010011101101", "append_field" )

	' foreach over DynamicBitset
	var ones = 0
	foreach bit in bs
		if bit then
			ones = ones + 1
		endif
	next
	Assert( ones = bs.count( ), "foreach count" )
endfunction

function TestEndianAndFields( )
	var bs = std.DynamicBitset( 130, false )
	bs.set_field_le( 60, 12, &HABC as UInt64 )
	Assert( bs.get_field_le( 60, 12 ) = &HABC as UInt64, "cross-word get_field_le" )
	Assert( bs.get_field( 60, 12 ) = &HABC as UInt64, "cross-word get_field" )

	' Big-endian bitfield: 0b10110100 (8 bits) => bit 0 is MSB (1), bit 7 is LSB (0)
	var be = std.DynamicBitset( 16, false )
	be.set_field_be( 3, 8, &HB4 as UInt64 )
	Assert( be.get_field_be( 3, 8 ) = &HB4 as UInt64, "get_field_be roundtrip" )
	' 0xB4 = 10110100 MSB-first -> in sequence order at [3..10]: 1,0,1,1,0,1,0,0
	Assert( be[3] and not be[4] and be[5] and be[6] and not be[7] and be[8] and not be[9] and not be[10], "set_field_be bit positions" )

	' Byte conversions & byte reversal
	var bytes = { &H12 as UInt8 as Byte, &H34 as UInt8 as Byte, &H56 as UInt8 as Byte }
	var le_bs = std.dynamic_bitset_from_bytes_le( bytes )
	var be_bs = std.dynamic_bitset_from_bytes_be( bytes )
	Assert( le_bs.size( ) = 24 and be_bs.size( ) = 24, "from_bytes size" )
	var out_le = le_bs.to_bytes_le( )
	var out_be = le_bs.to_bytes_be( )
	Assert( ( out_le[0] as UInt8 ) = &H12 and ( out_le[1] as UInt8 ) = &H34 and ( out_le[2] as UInt8 ) = &H56, "to_bytes_le" )
	Assert( ( out_be[0] as UInt8 ) = &H56 and ( out_be[1] as UInt8 ) = &H34 and ( out_be[2] as UInt8 ) = &H12, "to_bytes_be" )

	le_bs.reverse_bytes( )
	Assert( le_bs = be_bs, "reverse_bytes matches be" )

	var rbib = std.dynamic_bitset_from_bytes_le( { &H81 as UInt8 as Byte, &H0F as UInt8 as Byte } )
	rbib.reverse_bits_in_bytes( )
	var rbib_bytes = rbib.to_bytes_le( )
	Assert( ( rbib_bytes[0] as UInt8 ) = &H81 and ( rbib_bytes[1] as UInt8 ) = &HF0, "reverse_bits_in_bytes" )
endfunction

function TestBitwiseSetAndHash( )
	var a = std.DynamicBitset( "11001010" )
	var b = std.DynamicBitset( "10101100" )
	Assert( ( a & b ) as String = "10001000", "and op" )
	Assert( ( a | b ) as String = "11101110", "or op" )
	Assert( ( a ^ b ) as String = "01100110", "xor op" )
	Assert( ( !a ) as String = "00110101", "not op" )
	Assert( ( a << 2 ) as String = "00110010", "shl op" )
	Assert( ( a >> 2 ) as String = "00101000", "shr op" )

	var sub = std.DynamicBitset( "10001000" )
	Assert( sub.is_subset_of( a ), "is_subset_of" )
	Assert( sub.is_proper_subset_of( a ), "is_proper_subset_of" )
	Assert( not a.is_proper_subset_of( a ), "not proper subset of self" )
	Assert( a.is_superset_of( sub ), "is_superset_of" )
	Assert( a.intersects( b ), "intersects" )
	Assert( not a.is_disjoint( b ), "not disjoint" )
	Assert( a.is_disjoint( !a ), "disjoint with complement" )
	Assert( a.hamming_distance( b ) = 4, "hamming_distance" )
	Assert( a.count_and( b ) = 2, "count_and" )
	Assert( a.count_or( b ) = 6, "count_or" )
	Assert( a.count_xor( b ) = 4, "count_xor" )
	Assert( a.count_and_not( b ) = 2, "count_and_not" )
	Assert( a.mismatch( b ).value( ) = 1, "mismatch" )
	Assert( not a.mismatch( a ).has_value( ), "no mismatch" )

	var c = a
	c.and_not_with( b )
	Assert( c as String = "01000010", "and_not_with" )

	' HashMap key
	var map as std.HashMap( of std.DynamicBitset, Int64 )
	map[a] = 10
	map[b] = 20
	Assert( map[a] = 10 and map[b] = 20 and map.size( ) = 2, "HashMap key" )
	Assert( a > b, "compare >" )
	Assert( b < a, "compare <" )
endfunction

function TestAlgorithmsMultiWord( )
	var bs = std.DynamicBitset( 150, false )
	bs.set_bits( 5, 63, 64, 65, 66, 67, 140 )
	Assert( bs.count_ones( ) = 7, "multi count_ones" )
	Assert( bs.count_zeros( ) = 143, "multi count_zeros" )
	Assert( bs.count_trailing_zeros( ) = 5, "ctz 5" )
	Assert( bs.count_leading_zeros( ) = 9, "clz 9" )
	Assert( bs.count_trailing_ones( ) = 0, "cto 0" )
	Assert( bs.count_leading_ones( ) = 0, "clo 0" )

	Assert( bs.find_first_one( ).value( ) = 5, "find_first_one" )
	Assert( bs.find_first_one( 6 ).value( ) = 63, "find_first_one from 6" )
	Assert( bs.find_last_one( ).value( ) = 140, "find_last_one" )
	Assert( bs.find_first_zero( 63 ).value( ) = 68, "find_first_zero from 63" )
	Assert( bs.find_last_zero( ).value( ) = 149, "find_last_zero" )

	' Run across 64-bit boundary: bits 63..67 (length 5)
	Assert( bs.find_run_of_ones( 5 ).value( ) = 63, "find_run_of_ones cross-word" )
	Assert( not bs.find_run_of_ones( 6 ).has_value( ), "find_run_of_ones none" )
	Assert( bs.find_run_of_zeros( 70 ).value( ) = 68, "find_run_of_zeros cross-word" )

	' each_one
	var collected as Int64[]
	bs.each_one( function( idx as Int64 ) collected.append( idx ) )
	Assert( collected.size( ) = 7 and collected[0] = 5 and collected[1] = 63 and collected[6] = 140, "each_one" )

	' rank & select
	Assert( bs.rank_ones( 0 ) = 0, "rank_ones(0)" )
	Assert( bs.rank_ones( 64 ) = 2, "rank_ones(64)" )
	Assert( bs.rank_ones( 68 ) = 6, "rank_ones(68)" )
	Assert( bs.rank_zeros( 64 ) = 62, "rank_zeros(64)" )
	Assert( bs.select_one( 0 ).value( ) = 5, "select_one(0)" )
	Assert( bs.select_one( 1 ).value( ) = 63, "select_one(1)" )
	Assert( bs.select_one( 2 ).value( ) = 64, "select_one(2)" )
	Assert( bs.select_one( 6 ).value( ) = 140, "select_one(6)" )
	Assert( not bs.select_one( 7 ).has_value( ), "select_one(7) none" )
	Assert( bs.select_zero( 5 ).value( ) = 6, "select_zero(5)" )

	' find_pattern across word boundary
	var pat = std.DynamicBitset( "0111110" )
	Assert( bs.find_pattern( pat ).value( ) = 62, "find_pattern cross-word" )

	' reverse & rotate
	var orig = bs
	bs.reverse( )
	Assert( bs[149 - 5] and bs[149 - 140] and bs[149 - 63], "reverse multi-word" )
	bs.reverse( )
	Assert( bs = orig, "double reverse" )

	bs.rotate_left( 73 )
	bs.rotate_right( 73 )
	Assert( bs = orig, "rotate left/right roundtrip" )

	' next_combination: C(5, 2) = 10
	var comb = std.DynamicBitset( "11000" )
	var combos = 1
	while comb.next_combination( )
		combos = combos + 1
	wend
	Assert( combos = 10, "C(5,2) = 10" )
	Assert( comb as String = "11000", "next_combination wrapped" )
endfunction

function Main( ) as Int32
	TestBasicAndResize( )
	TestSequenceAndString( )
	TestEndianAndFields( )
	TestBitwiseSetAndHash( )
	TestAlgorithmsMultiWord( )
	std.io.println( "ok" )
	return 0
endfunction

' EXPECT: exit 0
' OUTPUT: 170141183460469231731687303715884105727 -170141183460469231731687303715884105728 340282366920938463463374607431768211455 128
function Main( ) as Int32
	' Untyped literals > Int64.Max or < Int64.Min default to Int128
	var i64_max = 9223372036854775807
	var i64_min = -9223372036854775808
	var i128_over = 9223372036854775808
	var i128_under = -9223372036854775809
	var max_i128 = 170141183460469231731687303715884105727
	var min_i128 = -170141183460469231731687303715884105728
	var max_i128_sep = 170_141_183_460_469_231_731_687_303_715_884_105_727
	var max_i128_zeros = 0000170141183460469231731687303715884105727
	var min_i128_hex = Int128( -&H80000000000000000000000000000000 )

	if not ( i64_max is Int64 ) or not ( i64_min is Int64 ) then
		return 1
	endif
	if not ( i128_over is Int128 ) or not ( i128_under is Int128 ) then
		return 2
	endif
	if not ( max_i128 is Int128 ) or not ( min_i128 is Int128 ) then
		return 3
	endif
	if max_i128 <> Int128.Max or max_i128_sep <> Int128.Max or max_i128_zeros <> Int128.Max then
		return 4
	endif
	if min_i128 <> Int128.Min or min_i128_hex <> Int128.Min then
		return 5
	endif

	' u/U suffix selects UInt64, or UInt128 above UInt64.Max
	var u64 = 128u
	var u64_upper = 128U
	var u64_hex = &HFFu
	var u64_bin = &B1010U
	var u64_max = 18446744073709551615u
	var u128_over = 18446744073709551616u
	var max_u128 = 340282366920938463463374607431768211455U
	var max_u128_hex = &HFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFu
	var u64_add = 128u + 1
	var u8 as UInt8
	u8 = 128u

	if not ( u64 is UInt64 ) or not ( u64_upper is UInt64 ) or not ( u64_hex is UInt64 ) or not ( u64_bin is UInt64 ) or not ( u64_max is UInt64 ) then
		return 6
	endif
	if not ( u128_over is UInt128 ) or not ( max_u128 is UInt128 ) or not ( max_u128_hex is UInt128 ) then
		return 7
	endif
	if not ( u64_add is UInt64 ) or u64_add <> 129u or u64 <> u64_upper or u64_hex <> 255u or u64_bin <> 10u or u8 <> UInt8( 128 ) then
		return 8
	endif
	if u64_max <> UInt64.Max or max_u128 <> UInt128.Max or max_u128_hex <> UInt128.Max then
		return 9
	endif

	std.io.println( "{} {} {} {}", max_i128, min_i128, max_u128, u64 )
	return 0
endfunction

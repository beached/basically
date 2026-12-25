' EXPECT: exit 0
' OUTPUT: OK

' Comprehensive tests for Żmij floating-point to_chars (shortest, fixed, scientific)
function Check( actual as String, expected as String, code as Int32 ) as Int32
	if actual <> expected then
		std.io.println( "FAIL {}: got '{}' expected '{}'", code, actual, expected )
		return code
	endif
	return 0
endfunction

function RoundTrip64( x as Float64 ) as Boolean
	var text = x as String
	var parsed = 0.0
	var r = std.numeric.from_chars( text, parsed )
	if not r.ok( ) or r.count <> text.size( ) then
		std.io.println( "RT64 parse fail: '{}' count={} size={}", text, r.count, text.size( ) )
		return false
	endif
	if std.bit_cast( UInt64, parsed ) <> std.bit_cast( UInt64, x ) then
		std.io.println( "RT64 mismatch: '{}' bits {} vs {}", text, std.bit_cast( UInt64, parsed ), std.bit_cast( UInt64, x ) )
		return false
	endif
	return true
endfunction

function RoundTrip32( x as Float32 ) as Boolean
	var text = x as String
	var parsed = 0.0 as Float32
	var r = std.numeric.from_chars( text, parsed )
	if not r.ok( ) or r.count <> text.size( ) then
		std.io.println( "RT32 parse fail: '{}' count={} size={}", text, r.count, text.size( ) )
		return false
	endif
	if std.bit_cast( UInt32, parsed ) <> std.bit_cast( UInt32, x ) then
		std.io.println( "RT32 mismatch: '{}' bits {} vs {}", text, std.bit_cast( UInt32, parsed ), std.bit_cast( UInt32, x ) )
		return false
	endif
	return true
endfunction

function Main( ) as Int32
	var err = 0 as Int32

	' 1. Special values (Float64)
	var pos_zero = 0.0
	var neg_zero = std.bit_cast( Float64, 1u << 63 )
	var pos_inf = std.bit_cast( Float64, &H7ff0000000000000u )
	var neg_inf = std.bit_cast( Float64, &Hfff0000000000000u )
	var pos_nan = std.bit_cast( Float64, &H7ff8000000000000u )
	var neg_nan = std.bit_cast( Float64, &Hfff8000000000000u )

	err = Check( pos_zero as String, "0.0", 1 )
	if err <> 0 then
		return err
	endif
	err = Check( neg_zero as String, "-0.0", 2 )
	if err <> 0 then
		return err
	endif
	err = Check( pos_inf as String, "inf", 3 )
	if err <> 0 then
		return err
	endif
	err = Check( neg_inf as String, "-inf", 4 )
	if err <> 0 then
		return err
	endif
	err = Check( pos_nan as String, "nan", 5 )
	if err <> 0 then
		return err
	endif
	err = Check( neg_nan as String, "nan", 6 )
	if err <> 0 then
		return err
	endif
	err = Check( std.format( "{:.0} {:.3} {:e} {:.2e}", pos_zero, neg_zero, neg_zero, pos_zero ), "0 -0.000 -0e+00 0.00e+00", 7 )
	if err <> 0 then
		return err
	endif
	err = Check( std.format( "{:.2} {:.2} {:.2} {:e}", pos_inf, neg_inf, neg_nan, neg_nan ), "inf -inf nan nan", 8 )
	if err <> 0 then
		return err
	endif

	' 2. Special values (Float32)
	var f_neg_zero = std.bit_cast( Float32, ( 1 as UInt32 ) << 31 )
	var f_pos_inf = std.bit_cast( Float32, &H7f800000u as UInt32 )
	var f_neg_inf = std.bit_cast( Float32, &Hff800000u as UInt32 )
	var f_neg_nan = std.bit_cast( Float32, &Hffc00000u as UInt32 )
	err = Check( std.format( "{} {} {} {}", f_neg_zero, f_pos_inf, f_neg_inf, f_neg_nan ), "-0.0 inf -inf nan", 9 )
	if err <> 0 then
		return err
	endif

	' 3. Extremes and subnormals (Float64 & Float32)
	var dbl_true_min = std.bit_cast( Float64, 1u )
	var dbl_max_sub = std.bit_cast( Float64, ( 1u << 52 ) - 1u )
	var dbl_min = std.bit_cast( Float64, 1u << 52 )
	var dbl_max = std.bit_cast( Float64, &H7fefffffffffffffu )
	err = Check( dbl_true_min as String, "5e-324", 10 )
	if err <> 0 then
		return err
	endif
	err = Check( dbl_max_sub as String, "2.225073858507201e-308", 11 )
	if err <> 0 then
		return err
	endif
	err = Check( dbl_min as String, "2.2250738585072014e-308", 12 )
	if err <> 0 then
		return err
	endif
	err = Check( dbl_max as String, "1.7976931348623157e+308", 13 )
	if err <> 0 then
		return err
	endif

	var flt_true_min = std.bit_cast( Float32, 1 as UInt32 )
	var flt_max_sub = std.bit_cast( Float32, ( ( 1 as UInt32 ) << 23 ) - ( 1 as UInt32 ) )
	var flt_min = std.bit_cast( Float32, ( 1 as UInt32 ) << 23 )
	var flt_max = std.bit_cast( Float32, &H7f7fffffu as UInt32 )
	err = Check( flt_true_min as String, "1e-45", 14 )
	if err <> 0 then
		return err
	endif
	err = Check( flt_max_sub as String, "1.1754942e-38", 15 )
	if err <> 0 then
		return err
	endif
	err = Check( flt_min as String, "1.1754944e-38", 16 )
	if err <> 0 then
		return err
	endif
	err = Check( flt_max as String, "3.4028235e+38", 17 )
	if err <> 0 then
		return err
	endif

	' 4. Shortest fixed vs scientific thresholds
	err = Check( ( 5.0507837461e-27 ) as String, "5.0507837461e-27", 18 )
	if err <> 0 then
		return err
	endif
	err = Check( ( 1e-4 ) as String, "0.0001", 19 )
	if err <> 0 then
		return err
	endif
	err = Check( ( 1e-5 ) as String, "1e-05", 20 )
	if err <> 0 then
		return err
	endif
	err = Check( ( 1e15 ) as String, "1000000000000000.0", 21 )
	if err <> 0 then
		return err
	endif
	err = Check( ( 1e16 ) as String, "1e+16", 22 )
	if err <> 0 then
		return err
	endif
	err = Check( ( 1e6 as Float32 ) as String, "1000000.0", 23 )
	if err <> 0 then
		return err
	endif
	err = Check( ( 1e7 as Float32 ) as String, "1e+07", 24 )
	if err <> 0 then
		return err
	endif

	' 5. Ties-to-even, carries, and small-value rounding in fixed & scientific
	err = Check( std.format( "{:.0} {:.0} {:.0} {:.0}", 0.5, 1.5, 2.5, 3.5 ), "0 2 2 4", 25 )
	if err <> 0 then
		return err
	endif
	err = Check( std.format( "{:.1} {:.1} {:.0} {:.1}", 9.99, 0.99, 0.99, 0.099 ), "10.0 1.0 1 0.1", 26 )
	if err <> 0 then
		return err
	endif
	err = Check( std.format( "{:.2e} {:.0e} {:.0e}", 9.999, 9.5, 0.5 ), "1.00e+01 1e+01 5e-01", 27 )
	if err <> 0 then
		return err
	endif
	err = Check( std.format( "{:.1} {:.1} {:.2} {:.2}", 0.25, 0.75, 0.125, 0.375 ), "0.2 0.8 0.12 0.38", 28 )
	if err <> 0 then
		return err
	endif
	err = Check( std.format( "{:.0} {:.0}", std.bit_cast( Float64, std.bit_cast( UInt64, 0.5 ) + 1u ), std.bit_cast( Float64, std.bit_cast( UInt64, 0.5 ) - 1u ) ), "1 0", 29 )
	if err <> 0 then
		return err
	endif

	' 6. High precision (> 18) and large fixed (BigInt path)
	err = Check( std.format( "{:.25}", 0.1 ), "0.1000000000000000055511151", 30 )
	if err <> 0 then
		return err
	endif
	err = Check( std.format( "{:.20e}", 0.1 ), "1.00000000000000005551e-01", 31 )
	if err <> 0 then
		return err
	endif
	err = Check( std.format( "{:.25}", 0.5 ), "0.5000000000000000000000000", 32 )
	if err <> 0 then
		return err
	endif
	err = Check( std.format( "{:.2}", 1e20 ), "100000000000000000000.00", 33 )
	if err <> 0 then
		return err
	endif
	err = Check( std.format( "{:.3e}", dbl_true_min ), "4.941e-324", 34 )
	if err <> 0 then
		return err
	endif
	err = Check( std.format( "{:.20e}", dbl_true_min ), "4.94065645841246544177e-324", 35 )
	if err <> 0 then
		return err
	endif
	err = Check( std.format( "{:.324}", dbl_true_min ).size( ) as String, "326", 36 )
	if err <> 0 then
		return err
	endif
	err = Check( std.format( "{:.2}", 0.1 as Float32 ), "0.10", 37 )
	if err <> 0 then
		return err
	endif
	err = Check( std.format( "{:.20}", 0.1 as Float32 ), "0.10000000149011611938", 38 )
	if err <> 0 then
		return err
	endif

	' 7. Round-trip tests over diverse bit patterns (Float64 & Float32)
	var specials64 = { 0.0, neg_zero, 1.0, -1.0, 0.1, 0.2, 0.3, 3.141592653589793, dbl_true_min, dbl_max_sub, dbl_min, dbl_max, -dbl_max, 1e-300, 1e300, 1e-100, 1e100 }
	foreach v in specials64
		if not RoundTrip64( v ) then
			return 40
		endif
	next

	' Powers of two and their immediate neighbors (irregular + regular boundaries)
	var exp64 = 1
	while exp64 < 2047
		var base_bits = ( exp64 as UInt64 ) << 52
		if not RoundTrip64( std.bit_cast( Float64, base_bits ) ) then
			return 41
		endif
		if not RoundTrip64( std.bit_cast( Float64, base_bits + 1u ) ) then
			return 42
		endif
		if not RoundTrip64( std.bit_cast( Float64, base_bits - 1u ) ) then
			return 43
		endif
		exp64 += 7
	wend

	' Pseudo-random Float64 bit patterns
	var state = &H123456789abcdef0u
	var i = 0
	while i < 2000
		state = state.mul_wrapped( 6364136223846793005u ).add_wrapped( 1442695040888963407u )
		var raw_exp = ( state >> 52 ) & &H7ffu
		if raw_exp <> &H7ffu then
			if not RoundTrip64( std.bit_cast( Float64, state ) ) then
				return 44
			endif
		endif
		i += 1
	wend

	' Powers of two and neighbors for Float32
	var exp32 = 1
	while exp32 < 255
		var base32 = ( exp32 as UInt32 ) << 23
		if not RoundTrip32( std.bit_cast( Float32, base32 ) ) then
			return 45
		endif
		if not RoundTrip32( std.bit_cast( Float32, base32 + ( 1 as UInt32 ) ) ) then
			return 46
		endif
		if not RoundTrip32( std.bit_cast( Float32, base32 - ( 1 as UInt32 ) ) ) then
			return 47
		endif
		exp32 += 1
	wend

	' Pseudo-random Float32 bit patterns
	var j = 0
	while j < 2000
		state = state.mul_wrapped( 6364136223846793005u ).add_wrapped( 1442695040888963407u )
		var bits32 = UInt32.from_wrapped( state >> 32 )
		var raw_exp32 = ( bits32 >> 23 ) & ( &Hffu as UInt32 )
		if raw_exp32 <> ( &Hffu as UInt32 ) then
			if not RoundTrip32( std.bit_cast( Float32, bits32 ) ) then
				return 48
			endif
		endif
		j += 1
	wend

	std.io.println( "OK" )
	return 0
endfunction

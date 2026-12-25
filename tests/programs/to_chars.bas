' EXPECT: exit 0
' OUTPUT: OK
' Tests for std.numeric.to_decimal and std.numeric.to_chars

alias num = std.numeric

function SliceText( buf as Char8[], start as Int64, count as Int64 ) as String
	var out = Char8[count]
	var i = 0
	while i < count
		out[i] = buf[start + i]
		i += 1
	wend
	return String( out )
endfunction

function BytesText( buf as Byte[], start as Int64, count as Int64 ) as String
	var out = Char8[count]
	var i = 0
	while i < count
		out[i] = buf[start + i] as UInt8 as Char8
		i += 1
	wend
	return String( out )
endfunction

function Check( actual as String, expected as String, code as Int32 ) as Int32
	if actual <> expected then
		std.io.println( "FAIL {}: got '{}' expected '{}'", code, actual, expected )
		return code
	endif
	return 0
endfunction

function Main( ) as Int32
	var err = 0 as Int32

	' 1. std.numeric.to_decimal (Float64)
	var d0 = num.to_decimal( 0.0 )
	if not d0.is_finite( ) or d0.significand <> 0u or d0.exponent <> 0 or d0.negative then
		return 1
	endif
	var dm0 = num.to_decimal( std.bit_cast( Float64, 1u << 63 ) )
	if not dm0.is_finite( ) or dm0.significand <> 0u or dm0.exponent <> 0 or not dm0.negative then
		return 2
	endif
	var d1 = num.to_decimal( 1.0 )
	if not d1.is_finite( ) or d1.significand <> 1u or d1.exponent <> 0 or d1.negative then
		return 3
	endif
	var d01 = num.to_decimal( 0.1 )
	if not d01.is_finite( ) or d01.significand <> 1u or d01.exponent <> -1 or d01.negative then
		return 4
	endif
	var d1234 = num.to_decimal( -12.34 )
	if not d1234.is_finite( ) or d1234.significand <> 1234u or d1234.exponent <> -2 or not d1234.negative then
		return 5
	endif
	var d_planck = num.to_decimal( 5.0507837461e-27 )
	if not d_planck.is_finite( ) or d_planck.significand <> 50507837461u or d_planck.exponent <> -37 or d_planck.negative then
		return 6
	endif
	var d_min_sub = num.to_decimal( std.bit_cast( Float64, 1u ) )
	if not d_min_sub.is_finite( ) or d_min_sub.significand <> 5u or d_min_sub.exponent <> -324 then
		return 7
	endif
	var d_inf = num.to_decimal( std.bit_cast( Float64, &H7ff0000000000000u ) )
	if d_inf.is_finite( ) or not d_inf.is_infinite( ) or d_inf.is_nan( ) or d_inf.negative then
		return 8
	endif
	var d_ninf = num.to_decimal( std.bit_cast( Float64, &Hfff0000000000000u ) )
	if d_ninf.is_finite( ) or not d_ninf.is_infinite( ) or not d_ninf.negative then
		return 9
	endif
	var d_nan = num.to_decimal( std.bit_cast( Float64, &Hfff8000000000000u ) )
	if d_nan.is_finite( ) or d_nan.is_infinite( ) or not d_nan.is_nan( ) or d_nan.negative then
		return 10
	endif

	' 2. std.numeric.to_decimal (Float32)
	var f01 = num.to_decimal( 0.1 as Float32 )
	if not f01.is_finite( ) or f01.significand <> 1u or f01.exponent <> -1 or f01.negative then
		return 11
	endif
	var f_sub = num.to_decimal( std.bit_cast( Float32, 1 as UInt32 ) )
	if not f_sub.is_finite( ) or f_sub.significand <> 1u or f_sub.exponent <> -45 then
		return 12
	endif
	var f_nan = num.to_decimal( std.bit_cast( Float32, &Hffc00000u as UInt32 ) )
	if not f_nan.is_nan( ) or f_nan.negative then
		return 13
	endif

	' 3. std.numeric.to_chars into Char8[] (shortest, general, fixed, scientific)
	var buf = Char8[64]
	var r = num.to_chars( buf, 3.14159 )
	if not r.ok( ) then
		return 20
	endif
	err = Check( SliceText( buf, 0, r.count ), "3.14159", 21 )
	if err <> 0 then
		return err
	endif

	r = num.to_chars( buf, 1234.5, num.CharsFormat.scientific )
	if not r.ok( ) then
		return 22
	endif
	err = Check( SliceText( buf, 0, r.count ), "1.2345e+03", 23 )
	if err <> 0 then
		return err
	endif

	r = num.to_chars( buf, 3.14159, num.CharsFormat.fixed, 2 )
	if not r.ok( ) then
		return 24
	endif
	err = Check( SliceText( buf, 0, r.count ), "3.14", 25 )
	if err <> 0 then
		return err
	endif

	r = num.to_chars( buf, 1234.5, num.CharsFormat.general, 3 )
	if not r.ok( ) then
		return 26
	endif
	err = Check( SliceText( buf, 0, r.count ), "1.23e+03", 27 )
	if err <> 0 then
		return err
	endif

	r = num.to_chars( buf, 12.34, num.CharsFormat.general, 4 )
	if not r.ok( ) then
		return 28
	endif
	err = Check( SliceText( buf, 0, r.count ), "12.34", 29 )
	if err <> 0 then
		return err
	endif

	r = num.to_chars( buf, 0.00123, num.CharsFormat.general, 2 )
	if not r.ok( ) then
		return 30
	endif
	err = Check( SliceText( buf, 0, r.count ), "0.0012", 31 )
	if err <> 0 then
		return err
	endif

	r = num.to_chars( buf, 0.0000123, num.CharsFormat.general, 2 )
	if not r.ok( ) then
		return 32
	endif
	err = Check( SliceText( buf, 0, r.count ), "1.2e-05", 33 )
	if err <> 0 then
		return err
	endif

	' High-precision general (BigInt path)
	r = num.to_chars( buf, 0.1, num.CharsFormat.general, 20 )
	if not r.ok( ) then
		return 34
	endif
	err = Check( SliceText( buf, 0, r.count ), "0.10000000000000000555", 35 )
	if err <> 0 then
		return err
	endif

	' Shortest fixed
	r = num.to_chars( buf, 1e-5, num.CharsFormat.fixed )
	if not r.ok( ) then
		return 36
	endif
	err = Check( SliceText( buf, 0, r.count ), "0.00001", 37 )
	if err <> 0 then
		return err
	endif

	' 4. Byte[] buffer with start offset and round-trip via from_chars
	var bytes = Byte[64]
	var r1 = num.to_chars( bytes, 1.5, 0 )
	if not r1.ok( ) then
		return 40
	endif
	bytes[r1.count] = 44 as UInt8 as Byte
	var r2 = num.to_chars( bytes, -2.25 as Float32, num.CharsFormat.fixed, 2, r1.count + 1 )
	if not r2.ok( ) then
		return 41
	endif
	err = Check( BytesText( bytes, 0, r1.count + 1 + r2.count ), "1.5,-2.25", 42 )
	if err <> 0 then
		return err
	endif
	var p1 = 0.0
	var p2 = 0.0 as Float32
	var pr1 = num.from_chars( bytes, p1, 0 )
	var pr2 = num.from_chars( bytes, p2, r1.count + 1 )
	if not pr1.ok( ) or not pr2.ok( ) or p1 <> 1.5 or p2 <> ( -2.25 as Float32 ) then
		return 43
	endif

	' 5. Buffer too small
	var tiny = Char8[3]
	var rt = num.to_chars( tiny, 3.14159 )
	if rt.ok( ) or rt.status <> num.FormatResult.buffer_too_small or rt.count <> 0 then
		return 50
	endif
	var rt_fit = num.to_chars( tiny, 1.5 )
	if not rt_fit.ok( ) or rt_fit.count <> 3 then
		return 51
	endif
	err = Check( SliceText( tiny, 0, 3 ), "1.5", 52 )
	if err <> 0 then
		return err
	endif

	' 6. Integer to_chars (all widths, extremes, bases 2..36, Char8[] & Byte[])
	var ibuf = Char8[140]
	var ir = num.to_chars( ibuf, 0 )
	if not ir.ok( ) then
		return 60
	endif
	err = Check( SliceText( ibuf, 0, ir.count ), "0", 61 )
	if err <> 0 then
		return err
	endif

	ir = num.to_chars( ibuf, -42 )
	err = Check( SliceText( ibuf, 0, ir.count ), "-42", 62 )
	if err <> 0 then
		return err
	endif

	ir = num.to_chars( ibuf, Int8.Min )
	err = Check( SliceText( ibuf, 0, ir.count ), "-128", 63 )
	if err <> 0 then
		return err
	endif

	ir = num.to_chars( ibuf, UInt8.Max )
	err = Check( SliceText( ibuf, 0, ir.count ), "255", 64 )
	if err <> 0 then
		return err
	endif

	ir = num.to_chars( ibuf, Int32.Min )
	err = Check( SliceText( ibuf, 0, ir.count ), "-2147483648", 65 )
	if err <> 0 then
		return err
	endif

	ir = num.to_chars( ibuf, Int64.Min )
	err = Check( SliceText( ibuf, 0, ir.count ), "-9223372036854775808", 66 )
	if err <> 0 then
		return err
	endif

	ir = num.to_chars( ibuf, Int64.Max )
	err = Check( SliceText( ibuf, 0, ir.count ), "9223372036854775807", 67 )
	if err <> 0 then
		return err
	endif

	ir = num.to_chars( ibuf, UInt64.Max )
	err = Check( SliceText( ibuf, 0, ir.count ), "18446744073709551615", 68 )
	if err <> 0 then
		return err
	endif

	ir = num.to_chars( ibuf, Int128.Min )
	err = Check( SliceText( ibuf, 0, ir.count ), "-170141183460469231731687303715884105728", 69 )
	if err <> 0 then
		return err
	endif

	ir = num.to_chars( ibuf, UInt128.Max )
	err = Check( SliceText( ibuf, 0, ir.count ), "340282366920938463463374607431768211455", 70 )
	if err <> 0 then
		return err
	endif

	' Magnitude boundaries of jeaiii path (10^2, 10^4, 10^6, 10^8, 10^16)
	ir = num.to_chars( ibuf, 99999999u )
	err = Check( SliceText( ibuf, 0, ir.count ), "99999999", 71 )
	if err <> 0 then
		return err
	endif
	ir = num.to_chars( ibuf, 100000000u )
	err = Check( SliceText( ibuf, 0, ir.count ), "100000000", 72 )
	if err <> 0 then
		return err
	endif
	ir = num.to_chars( ibuf, 10000000000000000u )
	err = Check( SliceText( ibuf, 0, ir.count ), "10000000000000000", 73 )
	if err <> 0 then
		return err
	endif

	' Bases 2, 16, 36
	ir = num.to_chars( ibuf, 255, 0, 16 )
	err = Check( SliceText( ibuf, 0, ir.count ), "ff", 74 )
	if err <> 0 then
		return err
	endif
	ir = num.to_chars( ibuf, -255, 0, 16 )
	err = Check( SliceText( ibuf, 0, ir.count ), "-ff", 75 )
	if err <> 0 then
		return err
	endif
	ir = num.to_chars( ibuf, 42, 0, 2 )
	err = Check( SliceText( ibuf, 0, ir.count ), "101010", 76 )
	if err <> 0 then
		return err
	endif
	ir = num.to_chars( ibuf, 1295, 0, 36 )
	err = Check( SliceText( ibuf, 0, ir.count ), "zz", 77 )
	if err <> 0 then
		return err
	endif

	' Byte[] with start offset and buffer_too_small
	var ib = Byte[16]
	var br1 = num.to_chars( ib, 12345, 0 )
	ib[br1.count] = 58 as UInt8 as Byte
	var br2 = num.to_chars( ib, 255 as UInt16, br1.count + 1, 16 )
	err = Check( BytesText( ib, 0, br1.count + 1 + br2.count ), "12345:ff", 78 )
	if err <> 0 then
		return err
	endif
	var small = Char8[2]
	var bs = num.to_chars( small, 100 )
	if bs.ok( ) or bs.status <> num.FormatResult.buffer_too_small or bs.count <> 0 then
		return 79
	endif

	' 7. View( of Char8[]/Byte[] ) and MutableView( of Char8[]/Byte[] )
	var vbuf = Char8[32]
	var vlen = 0
	if true then
		var mv = vbuf.mutable_view( 4, 20 )
		var vr1 = num.to_chars( mv, 3.25 )
		if not vr1.ok( ) or vr1.count <> 4 then
			return 80
		endif
		var vr2 = num.to_chars( mv, -99, vr1.count + 1 )
		if not vr2.ok( ) or vr2.count <> 3 then
			return 81
		endif
		mv[vr1.count] = 44 as Char8
		vlen = vr1.count + 1 + vr2.count
		' Also test from_chars on MutableView directly
		var parsed_mf = 0.0
		if not num.from_chars( mv, parsed_mf ).ok( ) or parsed_mf <> 3.25 then
			return 87
		endif
	endif
	var parsed_f = 0.0
	var parsed_i = 0
	if true then
		var rv = vbuf.view( 4, vlen )
		var fr1 = num.from_chars( rv, parsed_f )
		var fr2 = num.from_chars( rv, parsed_i, fr1.count + 1 )
		if not fr1.ok( ) or parsed_f <> 3.25 or not fr2.ok( ) or parsed_i <> -99 then
			return 82
		endif
	endif

	var bbuf = Byte[32]
	var blen = 0
	if true then
		var bmv = bbuf.mutable_view( 2, 16 )
		var bvr = num.to_chars( bmv, 2.5 as Float32, num.CharsFormat.fixed, 2 )
		if not bvr.ok( ) or bvr.count <> 4 then
			return 83
		endif
		blen = bvr.count
	endif
	if true then
		var brv = bbuf.view( 2, blen )
		var bf = 0.0 as Float32
		var bfr = num.from_chars( brv, bf )
		if not bfr.ok( ) or bf <> ( 2.5 as Float32 ) then
			return 84
		endif
	endif

	' Empty view handling
	if true then
		var empty_mv = vbuf.mutable_view( 0, 0 )
		if num.to_chars( empty_mv, 1.0 ).ok( ) then
			return 85
		endif
	endif
	if true then
		var empty_rv = vbuf.view( 0, 0 )
		if num.from_chars( empty_rv, parsed_f ).ok( ) then
			return 86
		endif
	endif

	std.io.println( "OK" )
	return 0
endfunction

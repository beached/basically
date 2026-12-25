' EXPECT: exit 0
' OUTPUT: ok
' Ported from daw_json_link: real_decimal_fallback_test, test_parse_real_lemire, float_output_test
alias num = std.numeric

class BigDec
	var digits as UInt8[]

	function BigDec( )
		digits.append( 0 as UInt8 )
	endfunction

	function from_u64( value as UInt64 )
		digits.clear( )
		var v = value
		var rev as UInt8[]
		if v = 0u then
			digits.append( 0 as UInt8 )
			return
		endif
		while v <> 0u
			rev.append( ( v % 10u ) as UInt8 )
			v = v / 10u
		wend
		var i = rev.size( ) - 1
		while i >= 0
			digits.append( rev[i] )
			i -= 1
		wend
	endfunction

	function multiply( factor as UInt64 )
		var carry = 0u
		var i = digits.size( ) - 1
		while i >= 0
			var v = ( digits[i] as UInt64 ) * factor + carry
			digits[i] = ( v % 10u ) as UInt8
			carry = v / 10u
			i -= 1
		wend
		if carry <> 0u then
			var prefix as UInt8[]
			while carry <> 0u
				prefix.append( ( carry % 10u ) as UInt8 )
				carry = carry / 10u
			wend
			var merged as UInt8[]
			var j = prefix.size( ) - 1
			while j >= 0
				merged.append( prefix[j] )
				j -= 1
			wend
			var k = 0
			while k < digits.size( )
				merged.append( digits[k] )
				k += 1
			wend
			digits = merged
		endif
	endfunction

	function decrement( )
		var i = digits.size( ) - 1
		while i >= 0
			if digits[i] <> ( 0 as UInt8 ) then
				digits[i] = digits[i] - ( 1 as UInt8 )
				break
			endif
			digits[i] = 9 as UInt8
			i -= 1
		wend
		if digits.size( ) > 1 and digits[0] = ( 0 as UInt8 ) then
			var trimmed as UInt8[]
			var j = 1
			while j < digits.size( )
				trimmed.append( digits[j] )
				j += 1
			wend
			digits = trimmed
		endif
	endfunction
endclass

function RepeatZero( n as Int64 ) as Char8[]
	var buf = Char8[n]
	var i = 0
	while i < n
		buf[i] = 48 as Char8
		i += 1
	wend
	return buf
endfunction

function ExactText( significand as UInt64, power2 as Int64 ) as String
	var bd = BigDec( )
	bd.from_u64( significand )
	if power2 >= 0 then
		var n = 0
		while n < power2
			bd.multiply( 2u )
			n += 1
		wend
		var buf = Char8[bd.digits.size( )]
		var i = 0
		while i < bd.digits.size( )
			buf[i] = ( 48 + ( bd.digits[i] as Int64 ) ) as Char8
			i += 1
		wend
		return String( buf )
	endif
	var n = 0
	var neg_p = -power2
	while n < neg_p
		bd.multiply( 5u )
		n += 1
	wend
	var dlen = bd.digits.size( )
	if dlen <= neg_p then
		var lead_zeros = neg_p - dlen + 1
		var buf = Char8[lead_zeros + 1 + dlen]
		buf[0] = 48 as Char8
		buf[1] = 46 as Char8
		var i = 0
		while i < lead_zeros - 1
			buf[2 + i] = 48 as Char8
			i += 1
		wend
		var j = 0
		while j < dlen
			buf[lead_zeros + 1 + j] = ( 48 + ( bd.digits[j] as Int64 ) ) as Char8
			j += 1
		wend
		return String( buf )
	endif
	var int_len = dlen - neg_p
	var buf = Char8[dlen + 1]
	var i = 0
	while i < int_len
		buf[i] = ( 48 + ( bd.digits[i] as Int64 ) ) as Char8
		i += 1
	wend
	buf[int_len] = 46 as Char8
	var j = 0
	while j < neg_p
		buf[int_len + 1 + j] = ( 48 + ( bd.digits[int_len + j] as Int64 ) ) as Char8
		j += 1
	wend
	return String( buf )
endfunction

function CheckF64( text as String, expected as Float64 ) as Boolean
	var v = 0.0
	var r = num.from_chars( text, v )
	var exp_bits = std.bit_cast( UInt64, expected )
	var exp_field = ( exp_bits >> 52 ) & &H7ffu
	if exp_field = &H7ffu then
		' Overflow to inf: from_chars reports out_of_range
		if r.status <> num.ParseResult.out_of_range then
			std.io.println( "FAIL F64 inf status={} text={}", r.status, text )
			return false
		endif
		return true
	endif
	if not r.ok( ) or r.count <> text.size( ) then
		std.io.println( "FAIL F64 parse status={} count={} len={} text={}", r.status, r.count, text.size( ), text )
		return false
	endif
	if std.bit_cast( UInt64, v ) <> exp_bits then
		std.io.println( "FAIL F64 bits got={:x} exp={:x} text={}", std.bit_cast( UInt64, v ), exp_bits, text )
		return false
	endif
	return true
endfunction

function CheckF32( text as String, expected as Float32 ) as Boolean
	var v = 0.0 as Float32
	var r = num.from_chars( text, v )
	var exp_bits = std.bit_cast( UInt32, expected )
	var exp_field = ( exp_bits >> 23 ) & ( &Hffu as UInt32 )
	if exp_field = ( &Hffu as UInt32 ) then
		if r.status <> num.ParseResult.out_of_range then
			std.io.println( "FAIL F32 inf status={} text={}", r.status, text )
			return false
		endif
		return true
	endif
	if not r.ok( ) or r.count <> text.size( ) then
		std.io.println( "FAIL F32 parse status={} count={} len={} text={}", r.status, r.count, text.size( ), text )
		return false
	endif
	if std.bit_cast( UInt32, v ) <> exp_bits then
		std.io.println( "FAIL F32 bits got={:x} exp={:x} text={}", std.bit_cast( UInt32, v ), exp_bits, text )
		return false
	endif
	return true
endfunction

function CheckF64OutOfRange( text as String ) as Boolean
	var v = 1.5
	var r = num.from_chars( text, v )
	if r.status <> num.ParseResult.out_of_range or r.count <> text.size( ) or v <> 1.5 then
		std.io.println( "FAIL F64 oor status={} count={} text={}", r.status, r.count, text )
		return false
	endif
	return true
endfunction

function CheckF32OutOfRange( text as String ) as Boolean
	var v = 1.5 as Float32
	var r = num.from_chars( text, v )
	if r.status <> num.ParseResult.out_of_range or r.count <> text.size( ) or v <> ( 1.5 as Float32 ) then
		std.io.println( "FAIL F32 oor status={} count={} text={}", r.status, r.count, text )
		return false
	endif
	return true
endfunction

function HasDot( s as String ) as Boolean
	var u = s.code_units( )
	var i = 0
	while i < u.size( )
		if u[i] = ( 46 as Char8 ) then
			return true
		endif
		i += 1
	wend
	return false
endfunction

function BelowHalfway( halfway as String, has_dot as Boolean ) as String
	var u = halfway.code_units( )
	if has_dot then
		var out = Char8[u.size( )]
		var i = 0
		while i < u.size( )
			out[i] = u[i]
			i += 1
		wend
		out[u.size( ) - 1] = 52 as Char8
		return String( out ) + "9999999999"
	endif
	var bd = BigDec( )
	bd.digits.clear( )
	var i = 0
	while i < u.size( )
		bd.digits.append( ( ( u[i] as UInt8 ) - ( 48 as UInt8 ) ) )
		i += 1
	wend
	bd.decrement( )
	var out = Char8[bd.digits.size( )]
	i = 0
	while i < bd.digits.size( )
		out[i] = ( 48 + ( bd.digits[i] as Int64 ) ) as Char8
		i += 1
	wend
	return String( out ) + ".9999999999"
endfunction

function CheckHalfwayF64( value as Float64, zeros900 as String ) as Boolean
	var bits = std.bit_cast( UInt64, value )
	var exp_field = ( ( bits >> 52 ) & &H7ffu ) as Int64
	var mantissa = bits & &Hfffffffffffffu
	var sig = mantissa
	var power2 = 1 - 1023 - 52
	if exp_field <> 0 then
		sig = mantissa | ( 1u << 52 )
		power2 = exp_field - 1023 - 52
	endif
	var next_val = std.bit_cast( Float64, bits + 1u )
	var even_val = next_val
	if ( bits & 1u ) = 0u then
		even_val = value
	endif
	var halfway = ExactText( 2u * sig + 1u, power2 - 1 )
	if not CheckF64( halfway, even_val ) then
		return false
	endif
	if not CheckF64( "-" + halfway, -even_val ) then
		return false
	endif
	var has_dot = HasDot( halfway )
	var above = halfway + ".0000000001"
	var padded = halfway + "." + zeros900
	if has_dot then
		above = halfway + "0000000001"
		padded = halfway + zeros900
	endif
	if not CheckF64( above, next_val ) then
		return false
	endif
	if not CheckF64( BelowHalfway( halfway, has_dot ), value ) then
		return false
	endif
	if not CheckF64( padded, even_val ) then
		return false
	endif
	if not CheckF64( padded + "1", next_val ) then
		return false
	endif
	if not CheckF64( padded + "1e0", next_val ) then
		return false
	endif
	return true
endfunction

function CheckHalfwayF32( value as Float32, zeros900 as String ) as Boolean
	var bits = std.bit_cast( UInt32, value )
	var exp_field = ( ( bits >> 23 ) & ( &Hffu as UInt32 ) ) as Int64
	var mantissa = ( bits & ( &H7fffffu as UInt32 ) ) as UInt64
	var sig = mantissa
	var power2 = 1 - 127 - 23
	if exp_field <> 0 then
		sig = mantissa | ( 1u << 23 )
		power2 = exp_field - 127 - 23
	endif
	var next_val = std.bit_cast( Float32, bits + ( 1 as UInt32 ) )
	var even_val = next_val
	if ( bits & ( 1 as UInt32 ) ) = ( 0 as UInt32 ) then
		even_val = value
	endif
	var halfway = ExactText( 2u * sig + 1u, power2 - 1 )
	if not CheckF32( halfway, even_val ) then
		return false
	endif
	if not CheckF32( "-" + halfway, -even_val ) then
		return false
	endif
	var has_dot = HasDot( halfway )
	var above = halfway + ".0000000001"
	var padded = halfway + "." + zeros900
	if has_dot then
		above = halfway + "0000000001"
		padded = halfway + zeros900
	endif
	if not CheckF32( above, next_val ) then
		return false
	endif
	if not CheckF32( BelowHalfway( halfway, has_dot ), value ) then
		return false
	endif
	if not CheckF32( padded, even_val ) then
		return false
	endif
	if not CheckF32( padded + "1", next_val ) then
		return false
	endif
	if not CheckF32( padded + "1e0", next_val ) then
		return false
	endif
	return true
endfunction

function CheckRoundTripF64( value as Float64 ) as Boolean
	var buf = Char8[64]
	var r1 = num.to_chars( buf, value )
	if not r1.ok( ) then
		return false
	endif
	var parsed = 0.0
	var p1 = num.from_chars( buf.view( 0, r1.count ), parsed )
	if not p1.ok( ) or p1.count <> r1.count or std.bit_cast( UInt64, parsed ) <> std.bit_cast( UInt64, value ) then
		std.io.println( "FAIL RT64 gen bits={:x} got={:x}", std.bit_cast( UInt64, value ), std.bit_cast( UInt64, parsed ) )
		return false
	endif
	var r2 = num.to_chars( buf, value, num.CharsFormat.scientific )
	if not r2.ok( ) then
		return false
	endif
	var p2 = num.from_chars( buf.view( 0, r2.count ), parsed )
	if not p2.ok( ) or p2.count <> r2.count or std.bit_cast( UInt64, parsed ) <> std.bit_cast( UInt64, value ) then
		std.io.println( "FAIL RT64 sci bits={:x} got={:x}", std.bit_cast( UInt64, value ), std.bit_cast( UInt64, parsed ) )
		return false
	endif
	return true
endfunction

function CheckRoundTripF32( value as Float32 ) as Boolean
	var buf = Char8[64]
	var r1 = num.to_chars( buf, value )
	if not r1.ok( ) then
		return false
	endif
	var parsed = 0.0 as Float32
	var p1 = num.from_chars( buf.view( 0, r1.count ), parsed )
	if not p1.ok( ) or p1.count <> r1.count or std.bit_cast( UInt32, parsed ) <> std.bit_cast( UInt32, value ) then
		std.io.println( "FAIL RT32 gen bits={:x} got={:x}", std.bit_cast( UInt32, value ), std.bit_cast( UInt32, parsed ) )
		return false
	endif
	var r2 = num.to_chars( buf, value, num.CharsFormat.scientific )
	if not r2.ok( ) then
		return false
	endif
	var p2 = num.from_chars( buf.view( 0, r2.count ), parsed )
	if not p2.ok( ) or p2.count <> r2.count or std.bit_cast( UInt32, parsed ) <> std.bit_cast( UInt32, value ) then
		std.io.println( "FAIL RT32 sci bits={:x} got={:x}", std.bit_cast( UInt32, value ), std.bit_cast( UInt32, parsed ) )
		return false
	endif
	return true
endfunction

function Main( ) as Int32
	var zeros900 = String( RepeatZero( 900 ) )
	var zeros2100 = String( RepeatZero( 2100 ) )

	' 1. Halfway points for Float64 (subnormals, boundaries, max, and random finite)
	var f64_cases = {
		std.bit_cast( Float64, 1u ),
		std.bit_cast( Float64, 2u ),
		std.bit_cast( Float64, 3u ),
		std.bit_cast( Float64, ( 1u << 52 ) - 1u ),
		std.bit_cast( Float64, 1u << 52 ),
		1.0,
		0.1,
		1.5,
		1.0 / 3.0,
		( 1u << 53 ) as Float64,
		( ( 1u << 53 ) as Float64 ) + 2.0,
		1e20,
		1e-20,
		std.bit_cast( Float64, &H7feffffffffffffeu ),
		std.bit_cast( Float64, std.bit_cast( UInt64, 1.0 ) - 1u ),
		std.bit_cast( Float64, &H7fefffffffffffffu )
	} as Float64[]
	var i = 0
	while i < f64_cases.size( )
		if not CheckHalfwayF64( f64_cases[i], zeros900 ) then
			return 1
		endif
		i += 1
	wend

	var rng = 42u
	var max_f64_bits = &H7fefffffffffffffu
	i = 0
	while i < 40
		rng = rng.mul_wrapped( 6364136223846793005u ).add_wrapped( 1442695040888963407u )
		var b = rng % max_f64_bits
		if not CheckHalfwayF64( std.bit_cast( Float64, b ), zeros900 ) then
			return 1
		endif
		i += 1
	wend

	' 2. Halfway points for Float32
	var f32_cases = {
		std.bit_cast( Float32, 1 as UInt32 ),
		std.bit_cast( Float32, 2 as UInt32 ),
		std.bit_cast( Float32, 3 as UInt32 ),
		std.bit_cast( Float32, ( ( 1 as UInt32 ) << 23 ) - ( 1 as UInt32 ) ),
		std.bit_cast( Float32, ( 1 as UInt32 ) << 23 ),
		1.0 as Float32,
		0.1 as Float32,
		1.5 as Float32,
		( 1.0 as Float32 ) / ( 3.0 as Float32 ),
		( 1u << 24 ) as Float32,
		( ( 1u << 24 ) as Float32 ) + ( 2.0 as Float32 ),
		1e20 as Float32,
		1e-20 as Float32,
		std.bit_cast( Float32, &H7f7ffffeu as UInt32 ),
		std.bit_cast( Float32, std.bit_cast( UInt32, 1.0 as Float32 ) - ( 1 as UInt32 ) ),
		std.bit_cast( Float32, &H7f7fffffu as UInt32 )
	} as Float32[]
	i = 0
	while i < f32_cases.size( )
		if not CheckHalfwayF32( f32_cases[i], zeros900 ) then
			return 1
		endif
		i += 1
	wend

	var max_f32_bits = &H7f7fffffu as UInt32
	i = 0
	while i < 60
		rng = rng.mul_wrapped( 6364136223846793005u ).add_wrapped( 1442695040888963407u )
		var b32 = UInt32.from_wrapped( rng >> 32 ) % max_f32_bits
		if not CheckHalfwayF32( std.bit_cast( Float32, b32 ), zeros900 ) then
			return 1
		endif
		i += 1
	wend

	' 3. Limits, zeros, huge exponents, 2100-digit zero runs
	if not CheckF64( "0", 0.0 ) or not CheckF64( "0.0", 0.0 ) or not CheckF64( "0.000000", 0.0 ) or not CheckF64( "0e5", 0.0 ) or not CheckF64( "0e-99999999999999999999", 0.0 ) or not CheckF64( "0.0e99999999999999999999", 0.0 ) or not CheckF64( "-0.0", -0.0 ) then
		return 1
	endif
	if not CheckF32( "0", 0.0 as Float32 ) or not CheckF32( "0.0", 0.0 as Float32 ) or not CheckF32( "0e-99999999999999999999", 0.0 as Float32 ) or not CheckF32( "-0.0", -( 0.0 as Float32 ) ) then
		return 1
	endif
	if not CheckF64( "1" + zeros2100 + "e-2100", 1.0 ) or not CheckF64( "0." + zeros2100 + "1e2101", 1.0 ) then
		return 1
	endif
	if not CheckF32( "1" + zeros2100 + "e-2100", 1.0 as Float32 ) or not CheckF32( "0." + zeros2100 + "1e2101", 1.0 as Float32 ) then
		return 1
	endif
	if not CheckF64OutOfRange( "1e99999999999999999999" ) or not CheckF64OutOfRange( "-1e99999999999999999999" ) or not CheckF64OutOfRange( "1e-99999999999999999999" ) or not CheckF64OutOfRange( "1e-9223372036854775808" ) or not CheckF64OutOfRange( "1e9223372036854775807" ) or not CheckF64OutOfRange( "1e+3000" ) or not CheckF64OutOfRange( "1E-3000" ) or not CheckF64OutOfRange( "1e309" ) then
		return 1
	endif
	if not CheckF32OutOfRange( "1e99999999999999999999" ) or not CheckF32OutOfRange( "1e-99999999999999999999" ) or not CheckF32OutOfRange( "1e39" ) or not CheckF32OutOfRange( "1e-50" ) then
		return 1
	endif

	' Max finite exact text and + ".1"
	var max64_text = ExactText( &H1fffffffffffffu, 1023 - 52 )
	if not CheckF64( max64_text, std.bit_cast( Float64, &H7fefffffffffffffu ) ) or not CheckF64( max64_text + ".1", std.bit_cast( Float64, &H7fefffffffffffffu ) ) then
		return 1
	endif
	var max32_text = ExactText( &Hffffffu, 127 - 23 )
	if not CheckF32( max32_text, std.bit_cast( Float32, &H7f7fffffu as UInt32 ) ) or not CheckF32( max32_text + ".1", std.bit_cast( Float32, &H7f7fffffu as UInt32 ) ) then
		return 1
	endif

	' 4. Round-trip to_chars -> from_chars for every power of 2 (normal + subnormal)
	var e64 = 1u
	while e64 <= 2046u
		var v = std.bit_cast( Float64, e64 << 52 )
		if not CheckRoundTripF64( v ) or not CheckRoundTripF64( -v ) then
			return 1
		endif
		e64 += 1u
	wend
	var b64 = 0
	while b64 < 52
		if not CheckRoundTripF64( std.bit_cast( Float64, 1u << b64 ) ) then
			return 1
		endif
		b64 += 1
	wend
	var e32 = 1 as UInt32
	while e32 <= ( 254 as UInt32 )
		var v = std.bit_cast( Float32, e32 << 23 )
		if not CheckRoundTripF32( v ) or not CheckRoundTripF32( -v ) then
			return 1
		endif
		e32 += ( 1 as UInt32 )
	wend
	var b32 = 0
	while b32 < 23
		if not CheckRoundTripF32( std.bit_cast( Float32, ( 1 as UInt32 ) << b32 ) ) then
			return 1
		endif
		b32 += 1
	wend

	' Random finite round-trips
	i = 0
	while i < 2000
		rng = rng.mul_wrapped( 6364136223846793005u ).add_wrapped( 1442695040888963407u )
		var f64b = rng
		if ( ( f64b >> 52 ) & &H7ffu ) <> &H7ffu then
			if not CheckRoundTripF64( std.bit_cast( Float64, f64b ) ) then
				return 1
			endif
		endif
		var f32b = UInt32.from_wrapped( rng >> 32 )
		if ( ( f32b >> 23 ) & ( &Hffu as UInt32 ) ) <> ( &Hffu as UInt32 ) then
			if not CheckRoundTripF32( std.bit_cast( Float32, f32b ) ) then
				return 1
			endif
		endif
		i += 1
	wend

	std.io.println( "ok" )
	return 0
endfunction

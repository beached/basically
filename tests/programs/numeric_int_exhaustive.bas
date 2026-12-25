' EXPECT: exit 0
' OUTPUT: ok
' Ported from daw_json_link: known_bounds_integer_test + number_range_check_test + base 2..36 round-trips
alias num = std.numeric

function DigitsValue( text as String ) as UInt64
	var u = text.code_units( )
	var result = 0u
	var i = 0
	while i < u.size( )
		result = result * 10u + ( ( ( u[i] as UInt8 ) - ( 48 as UInt8 ) ) as UInt64 )
		i += 1
	wend
	return result
endfunction

function RandomDigits( rng as UInt64 mutable, n as Int64 ) as String
	var buf = Char8[n]
	rng = rng.mul_wrapped( 6364136223846793005u ).add_wrapped( 1442695040888963407u )
	buf[0] = ( 49 + ( ( rng % 9u ) as Int64 ) ) as Char8
	var idx = 1
	if n = 20 then
		buf[0] = 49 as Char8
		buf[1] = 55 as Char8
		idx = 2
	endif
	while idx < n
		rng = rng.mul_wrapped( 6364136223846793005u ).add_wrapped( 1442695040888963407u )
		buf[idx] = ( 48 + ( ( rng % 10u ) as Int64 ) ) as Char8
		idx += 1
	wend
	return String( buf )
endfunction

function CheckIntOk( text as String, expected ) as Boolean
	alias K = std.refl.typeof( expected )
	var v = 0 as K
	var r = num.from_chars( text, v )
	if not r.ok( ) or r.count <> text.size( ) or v <> expected then
		std.io.println( "FAIL ok text={} got={} exp={} status={}", text, v, expected, r.status )
		return false
	endif
	var u = text.code_units( )
	var v2 = 0 as K
	var r2 = num.from_chars( u.view( ), v2 )
	if not r2.ok( ) or r2.count <> u.size( ) or v2 <> expected then
		std.io.println( "FAIL view text={} got={} exp={}", text, v2, expected )
		return false
	endif
	return true
endfunction

function CheckIntOor( text as String, sentinel ) as Boolean
	alias K = std.refl.typeof( sentinel )
	var v = sentinel
	var r = num.from_chars( text, v )
	if r.status <> num.ParseResult.out_of_range or r.count <> text.size( ) or v <> sentinel then
		std.io.println( "FAIL oor text={} status={} count={} v={}", text, r.status, r.count, v )
		return false
	endif
	return true
endfunction

function CheckRoundTripInt( value ) as Boolean
	alias K = std.refl.typeof( value )
	var bases = { 2, 8, 10, 16, 36 } as Int64[]
	var buf = Char8[140]
	var i = 0
	while i < bases.size( )
		var base = bases[i]
		var w = num.to_chars( buf, value, 0, base )
		if not w.ok( ) then
			std.io.println( "FAIL to_chars value={} base={}", value, base )
			return false
		endif
		var parsed = 0 as K
		var r = num.from_chars( buf.view( 0, w.count ), parsed, 0, base )
		if not r.ok( ) or r.count <> w.count or parsed <> value then
			std.io.println( "FAIL int RT value={} base={} got={}", value, base, parsed )
			return false
		endif
		i += 1
	wend
	return true
endfunction

function Main( ) as Int32
	' 1. Unsigned 64-bit: every length 1..20 digits, 40 random values each + boundaries
	var rng = 1u
	var n = 1
	while n <= 20
		var k = 0
		while k < 40
			var digits = RandomDigits( rng, n )
			if not CheckIntOk( digits, DigitsValue( digits ) ) then
				return 1
			endif
			k += 1
		wend
		n += 1
	wend
	if not CheckIntOk( "0", 0u ) or not CheckIntOk( "9", 9u ) or not CheckIntOk( "9999999999999999", 9999999999999999u ) or not CheckIntOk( "10000000000000000", 10000000000000000u ) or not CheckIntOk( "10000000000000000000", 10000000000000000000u ) or not CheckIntOk( "18446744073709551615", UInt64.Max ) then
		return 1
	endif

	' 2. Signed 64-bit: every length 1..19 digits, positive and negative
	rng = 2u
	n = 1
	while n <= 19
		var k = 0
		while k < 40
			var digits = RandomDigits( rng, n )
			if n = 19 then
				var u = digits.code_units( )
				if u[0] = ( 57 as Char8 ) then
					var copy = Char8[u.size( )]
					var j = 0
					while j < u.size( )
						copy[j] = u[j]
						j += 1
					wend
					copy[0] = 56 as Char8
					digits = String( copy )
				endif
			endif
			var mag = DigitsValue( digits ) as Int64
			if not CheckIntOk( digits, mag ) or not CheckIntOk( "-" + digits, -mag ) then
				return 1
			endif
			k += 1
		wend
		n += 1
	wend
	if not CheckIntOk( "9223372036854775807", Int64.Max ) or not CheckIntOk( "-9223372036854775808", Int64.Min ) or not CheckIntOk( "-0", 0 ) then
		return 1
	endif

	' 3. Range check boundaries and one-past-limit (number_range_check_test)
	if not CheckIntOk( "142", 142 as UInt8 ) or not CheckIntOk( "255", 255 as UInt8 ) then
		return 1
	endif
	if not CheckIntOk( "127", 127 as Int8 ) or not CheckIntOk( "-127", -127 as Int8 ) or not CheckIntOk( "-128", Int8.Min ) then
		return 1
	endif
	if not CheckIntOk( "65535", UInt16.Max ) or not CheckIntOk( "32767", Int16.Max ) or not CheckIntOk( "-32768", Int16.Min ) then
		return 1
	endif
	if not CheckIntOk( "4294967295", UInt32.Max ) or not CheckIntOk( "2147483647", Int32.Max ) or not CheckIntOk( "-2147483647", -Int32.Max ) or not CheckIntOk( "-2147483648", Int32.Min ) then
		return 1
	endif
	if not CheckIntOor( "256", 5 as UInt8 ) or not CheckIntOor( "257", 5 as UInt8 ) or not CheckIntOor( "128", 5 as Int8 ) or not CheckIntOor( "-129", 5 as Int8 ) then
		return 1
	endif
	if not CheckIntOor( "65536", 5 as UInt16 ) or not CheckIntOor( "32768", 5 as Int16 ) or not CheckIntOor( "-32769", 5 as Int16 ) then
		return 1
	endif
	if not CheckIntOor( "4294967296", 5 as UInt32 ) or not CheckIntOor( "2147483648", 5 as Int32 ) or not CheckIntOor( "-2147483649", 5 as Int32 ) or not CheckIntOor( "4294967296", 5 as Int32 ) or not CheckIntOor( "18446744073709551617", 5 as Int32 ) then
		return 1
	endif
	if not CheckIntOor( "9223372036854775808", 5 ) or not CheckIntOor( "-9223372036854775809", 5 ) then
		return 1
	endif
	if not CheckIntOor( "18446744073709551616", 5u ) or not CheckIntOor( "30000000000000000000", 5u ) or not CheckIntOor( "99999999999999999999", 5u ) or not CheckIntOor( "100000000000000000000", 5u ) then
		return 1
	endif
	if not CheckIntOor( "170141183460469231731687303715884105728", 5 as Int128 ) or not CheckIntOor( "-170141183460469231731687303715884105729", 5 as Int128 ) or not CheckIntOor( "340282366920938463463374607431768211456", 5 as UInt128 ) then
		return 1
	endif

	' 4. Round-trip to_chars -> from_chars across bases 2, 8, 10, 16, 36 for all 10 integer types
	if not CheckRoundTripInt( Int8.Min ) or not CheckRoundTripInt( Int8.Max ) or not CheckRoundTripInt( 0 as Int8 ) or not CheckRoundTripInt( UInt8.Max ) then
		return 1
	endif
	if not CheckRoundTripInt( Int16.Min ) or not CheckRoundTripInt( Int16.Max ) or not CheckRoundTripInt( UInt16.Max ) then
		return 1
	endif
	if not CheckRoundTripInt( Int32.Min ) or not CheckRoundTripInt( Int32.Max ) or not CheckRoundTripInt( UInt32.Max ) then
		return 1
	endif
	if not CheckRoundTripInt( Int64.Min ) or not CheckRoundTripInt( Int64.Max ) or not CheckRoundTripInt( UInt64.Max ) then
		return 1
	endif
	if not CheckRoundTripInt( Int128.Min ) or not CheckRoundTripInt( Int128.Max ) or not CheckRoundTripInt( 0 as Int128 ) or not CheckRoundTripInt( UInt128.Max ) then
		return 1
	endif

	std.io.println( "ok" )
	return 0
endfunction

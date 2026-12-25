' EXPECT: exit 0
' OUTPUT: OK
' Comprehensive tests for pure-Basically float from_chars (Eisel-Lemire + decimal fallback)

alias num = std.numeric

function ParseConst( ) as Float64
	var v = 0.0
	_ = num.from_chars( "3.141592653589793", v )
	return v
endfunction

const pi_const = ParseConst( )

function Main( ) as Int32
	if pi_const <> 3.141592653589793 then
		return 1
	endif

	' Extremes & subnormals (Float64)
	var d = 0.0
	var r = num.from_chars( "5e-324", d )
	if not r.ok( ) or r.count <> 6 or std.bit_cast( UInt64, d ) <> 1u then
		return 2
	endif
	r = num.from_chars( "2.225073858507201e-308", d )
	if not r.ok( ) or std.bit_cast( UInt64, d ) <> ( ( 1u << 52 ) - 1u ) then
		return 3
	endif
	r = num.from_chars( "2.2250738585072014e-308", d )
	if not r.ok( ) or std.bit_cast( UInt64, d ) <> ( 1u << 52 ) then
		return 4
	endif
	r = num.from_chars( "1.7976931348623157e+308", d )
	if not r.ok( ) or std.bit_cast( UInt64, d ) <> &H7fefffffffffffffu then
		return 5
	endif

	' Extremes & subnormals (Float32)
	var f = 0.0 as Float32
	r = num.from_chars( "1.4012985e-45", f )
	if not r.ok( ) or std.bit_cast( UInt32, f ) <> ( 1 as UInt32 ) then
		return 6
	endif
	r = num.from_chars( "3.4028235e+38", f )
	if not r.ok( ) or std.bit_cast( UInt32, f ) <> ( &H7f7fffffu as UInt32 ) then
		return 7
	endif

	' -0.0 and 0e999
	r = num.from_chars( "-0.0", d )
	if not r.ok( ) or std.bit_cast( UInt64, d ) <> ( 1u << 63 ) then
		return 8
	endif
	r = num.from_chars( "0e999", d )
	if not r.ok( ) or std.bit_cast( UInt64, d ) <> 0u then
		return 9
	endif

	' Special values: inf, -infinity, nan, nan(abc_123)
	r = num.from_chars( "-InFiNiTy!", d )
	if not r.ok( ) or r.count <> 9 or std.bit_cast( UInt64, d ) <> &Hfff0000000000000u then
		return 10
	endif
	r = num.from_chars( "NaN(abc_123)rest", d )
	if not r.ok( ) or r.count <> 12 or d = d then
		return 11
	endif

	' Leading/trailing dot and exponent rollback
	r = num.from_chars( ".5", d )
	if not r.ok( ) or r.count <> 2 or d <> 0.5 then
		return 12
	endif
	r = num.from_chars( "5.", d )
	if not r.ok( ) or r.count <> 2 or d <> 5.0 then
		return 13
	endif
	r = num.from_chars( "1.5e+x", d )
	if not r.ok( ) or r.count <> 3 or d <> 1.5 then
		return 14
	endif
	r = num.from_chars( ".", d )
	if r.ok( ) or r.status <> num.ParseResult.not_a_number or r.count <> 0 then
		return 15
	endif

	' Underflow and overflow -> out_of_range, value untouched
	d = 42.0
	r = num.from_chars( "1e-999", d )
	if r.ok( ) or r.status <> num.ParseResult.out_of_range or r.count <> 6 or d <> 42.0 then
		return 16
	endif
	r = num.from_chars( "1e999", d )
	if r.ok( ) or r.status <> num.ParseResult.out_of_range or r.count <> 5 or d <> 42.0 then
		return 17
	endif

	' Exact >19-digit halfway tie cases (exercising DecimalSeq exact fallback)
	' Exact midpoint between 1.0 and 1.0 + 2^-52 is 1 + 2^-53 = 1.00000000000000011102230246251565404236316680908203125
	' Tie rounds to even (1.0); adding 1 in the last digit rounds up (1.0 + 2^-52)
	var tie_even = "1.00000000000000011102230246251565404236316680908203125"
	var tie_above = "1.000000000000000111022302462515654042363166809082031250000000001"
	r = num.from_chars( tie_even, d )
	if not r.ok( ) or std.bit_cast( UInt64, d ) <> std.bit_cast( UInt64, 1.0 ) then
		return 18
	endif
	r = num.from_chars( tie_above, d )
	if not r.ok( ) or std.bit_cast( UInt64, d ) <> ( std.bit_cast( UInt64, 1.0 ) + 1u ) then
		return 19
	endif

	' Exact midpoint between 1.0 + 2^-52 (odd) and 1.0 + 2^-51 (even):
	' 1 + 3*2^-53 = 1.00000000000000033306690738754696212708950042724609375 -> rounds up to even (1.0 + 2^-51)
	var tie_odd = "1.00000000000000033306690738754696212708950042724609375"
	r = num.from_chars( tie_odd, d )
	if not r.ok( ) or std.bit_cast( UInt64, d ) <> ( std.bit_cast( UInt64, 1.0 ) + 2u ) then
		return 20
	endif

	std.io.println( "OK" )
	return 0
endfunction

' EXPECT: exit 0
' from_chars and to_chars with views, and a type that parses and writes itself
class Number
	var value = 0

	unsafe function from_chars( units as Char8[], start as Int64 = 0 ) as std.numeric.ParseResult
		return std.numeric.from_chars( units, value, start )
	endfunction

	unsafe function from_chars( units as Byte[], start as Int64 = 0 ) as std.numeric.ParseResult
		return std.numeric.from_chars( units, value, start )
	endfunction

	unsafe function to_chars( bytes as MutableView( of Byte[] ), start as Int64 = 0 ) as std.numeric.FormatResult
		return std.numeric.to_chars( bytes, value, start )
	endfunction
endclass

unsafe function Main( ) as Int32
	var units = { "1".code_units( )[0], "2".code_units( )[0] } as Char8[]
	var bytes = Byte[2]
	bytes[0] = 51u8 as Byte
	bytes[1] = 52u8 as Byte

	var whole = 0
	var part = 0u8
	var real = 0.0
	if not std.numeric.from_chars( units.mutable_view( ), whole ).ok( ) or whole <> 12 then
		return 1
	endif
	if not std.numeric.from_chars( bytes.view( ), whole ).ok( ) or whole <> 34 then
		return 2
	endif
	if not std.numeric.from_chars( bytes.mutable_view( ), real ).ok( ) or real <> 34.0 then
		return 3
	endif
	if not std.numeric.from_chars( bytes.mutable_view( ), part, 1 ).ok( ) or part <> 4u8 then
		return 4
	endif

	var n as Number
	if not std.numeric.from_chars( units.mutable_view( ), n ).ok( ) or n.value <> 12 then
		return 10
	endif
	if not std.numeric.from_chars( bytes.view( ), n ).ok( ) or n.value <> 34 then
		return 11
	endif
	if not std.numeric.from_chars( bytes.mutable_view( ), n, 1 ).ok( ) or n.value <> 4 then
		return 12
	endif

	var out = Byte[8]
	if std.numeric.to_chars( out.mutable_view( ), n ).count <> 1 or ( out[0] as UInt8 ) <> 52u8 then
		return 20
	endif
	if std.numeric.to_chars( out.mutable_view( ), -25 ).count <> 3 or ( out[2] as UInt8 ) <> 53u8 then
		return 21
	endif
	if std.numeric.to_chars( out.mutable_view( ), 250u8 ).count <> 3 or ( out[0] as UInt8 ) <> 50u8 then
		return 22
	endif
	return 0
endfunction

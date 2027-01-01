' ----------------------------------------------------------------------------
' Numbers from text
' ----------------------------------------------------------------------------

namespace std.numeric
	' What from_chars did
	class ParseResult
		const parsed = 0
		const not_a_number = 1
		const out_of_range = 2

		' How many elements the number has, from start on.  0 when there is none
		var count = 0
		' One of the constants above
		var status = 0

		function ParseResult( )
		endfunction

		function ParseResult( count as Int64, status as Int64 )
			self.count = count
			self.status = status
		endfunction

		function ok( ) as Boolean
			return status = parsed
		endfunction
	endclass

	' Reads the number that starts at start, of value's type, as C++'s
	' std::from_chars does: the longest text that is a number, with a - when
	' negative.  A + or a space before it is not part of a number, and the
	' locale is never used.  value is only changed when there is a number that
	' fits its type.  A start past the end is a precondition violation.  For
	' integers, base is 2 to 36 (default 10)
	function from_chars( of T )( readonly text as String, value as T mutable, start as Int64 = 0 ) as std.numeric.ParseResult where T is Float64 or T is Float32
		pre( start >= 0 and start <= text.size( ), "start {} out of range for size {}", start, text.size( ) )
		return text.__FromChars( value, start )
	endfunction

	function from_chars( of T )( readonly text as String, value as T mutable, start as Int64 = 0, base as Int64 = 10 ) as std.numeric.ParseResult where T is Int8 or T is Int16 or T is Int32 or T is Int64 or T is Int128 or T is UInt8 or T is UInt16 or T is UInt32 or T is UInt64 or T is UInt128
		pre( start >= 0 and start <= text.size( ), "start {} out of range for size {}", start, text.size( ) )
		pre( base >= 2 and base <= 36, "base {} out of range (2 to 36)", base )
		return text.__FromChars( value, start, base )
	endfunction

	function from_chars( of T )( readonly units as Char8[], value as T mutable, start as Int64 = 0 ) as std.numeric.ParseResult where T is Float64 or T is Float32
		pre( start >= 0 and start <= units.size( ), "start {} out of range for size {}", start, units.size( ) )
		return std.numeric.__FromUnits( units, value, start )
	endfunction

	function from_chars( of T )( readonly units as Char8[], value as T mutable, start as Int64 = 0, base as Int64 = 10 ) as std.numeric.ParseResult where T is Int8 or T is Int16 or T is Int32 or T is Int64 or T is Int128 or T is UInt8 or T is UInt16 or T is UInt32 or T is UInt64 or T is UInt128
		pre( start >= 0 and start <= units.size( ), "start {} out of range for size {}", start, units.size( ) )
		pre( base >= 2 and base <= 36, "base {} out of range (2 to 36)", base )
		return std.numeric.__FromUnits( units, value, start, base )
	endfunction

	' The bytes are ASCII text
	function from_chars( of T )( readonly bytes as Byte[], value as T mutable, start as Int64 = 0 ) as std.numeric.ParseResult where T is Float64 or T is Float32
		pre( start >= 0 and start <= bytes.size( ), "start {} out of range for size {}", start, bytes.size( ) )
		return std.numeric.__FromUnits( bytes, value, start )
	endfunction

	function from_chars( of T )( readonly bytes as Byte[], value as T mutable, start as Int64 = 0, base as Int64 = 10 ) as std.numeric.ParseResult where T is Int8 or T is Int16 or T is Int32 or T is Int64 or T is Int128 or T is UInt8 or T is UInt16 or T is UInt32 or T is UInt64 or T is UInt128
		pre( start >= 0 and start <= bytes.size( ), "start {} out of range for size {}", start, bytes.size( ) )
		pre( base >= 2 and base <= 36, "base {} out of range (2 to 36)", base )
		return std.numeric.__FromUnits( bytes, value, start, base )
	endfunction

	unsafe function from_chars( of T )( readonly view as View( of Char8[] ), value as T mutable, start as Int64 = 0 ) as std.numeric.ParseResult where T is Float64 or T is Float32
		pre( start >= 0 and start <= view.size( ), "start {} out of range for size {}", start, view.size( ) )
		if view.is_empty( ) then
			return std.numeric.__FromUnits( Char8[0], value, 0 )
		endif
		return std.numeric.__FromUnits( std.sys.view( Char8, view.__Data( ), view.size( ) ), value, start )
	endfunction

	unsafe function from_chars( of T )( readonly view as View( of Char8[] ), value as T mutable, start as Int64 = 0, base as Int64 = 10 ) as std.numeric.ParseResult where T is Int8 or T is Int16 or T is Int32 or T is Int64 or T is Int128 or T is UInt8 or T is UInt16 or T is UInt32 or T is UInt64 or T is UInt128
		pre( start >= 0 and start <= view.size( ), "start {} out of range for size {}", start, view.size( ) )
		pre( base >= 2 and base <= 36, "base {} out of range (2 to 36)", base )
		if view.is_empty( ) then
			return std.numeric.__FromUnits( Char8[0], value, 0, base )
		endif
		return std.numeric.__FromUnits( std.sys.view( Char8, view.__Data( ), view.size( ) ), value, start, base )
	endfunction

	unsafe function from_chars( of T )( readonly view as MutableView( of Char8[] ), value as T mutable, start as Int64 = 0 ) as std.numeric.ParseResult where T is Float64 or T is Float32
		pre( start >= 0 and start <= view.size( ), "start {} out of range for size {}", start, view.size( ) )
		if view.is_empty( ) then
			return std.numeric.__FromUnits( Char8[0], value, 0 )
		endif
		return std.numeric.__FromUnits( std.sys.view( Char8, view.__Data( ), view.size( ) ), value, start )
	endfunction

	unsafe function from_chars( of T )( readonly view as MutableView( of Char8[] ), value as T mutable, start as Int64 = 0, base as Int64 = 10 ) as std.numeric.ParseResult where T is Int8 or T is Int16 or T is Int32 or T is Int64 or T is Int128 or T is UInt8 or T is UInt16 or T is UInt32 or T is UInt64 or T is UInt128
		pre( start >= 0 and start <= view.size( ), "start {} out of range for size {}", start, view.size( ) )
		pre( base >= 2 and base <= 36, "base {} out of range (2 to 36)", base )
		if view.is_empty( ) then
			return std.numeric.__FromUnits( Char8[0], value, 0, base )
		endif
		return std.numeric.__FromUnits( std.sys.view( Char8, view.__Data( ), view.size( ) ), value, start, base )
	endfunction

	unsafe function from_chars( of T )( readonly view as View( of Byte[] ), value as T mutable, start as Int64 = 0 ) as std.numeric.ParseResult where T is Float64 or T is Float32
		pre( start >= 0 and start <= view.size( ), "start {} out of range for size {}", start, view.size( ) )
		if view.is_empty( ) then
			return std.numeric.__FromUnits( Byte[0], value, 0 )
		endif
		return std.numeric.__FromUnits( std.sys.view( Byte, view.__Data( ), view.size( ) ), value, start )
	endfunction

	unsafe function from_chars( of T )( readonly view as View( of Byte[] ), value as T mutable, start as Int64 = 0, base as Int64 = 10 ) as std.numeric.ParseResult where T is Int8 or T is Int16 or T is Int32 or T is Int64 or T is Int128 or T is UInt8 or T is UInt16 or T is UInt32 or T is UInt64 or T is UInt128
		pre( start >= 0 and start <= view.size( ), "start {} out of range for size {}", start, view.size( ) )
		pre( base >= 2 and base <= 36, "base {} out of range (2 to 36)", base )
		if view.is_empty( ) then
			return std.numeric.__FromUnits( Byte[0], value, 0, base )
		endif
		return std.numeric.__FromUnits( std.sys.view( Byte, view.__Data( ), view.size( ) ), value, start, base )
	endfunction

	unsafe function from_chars( of T )( readonly view as MutableView( of Byte[] ), value as T mutable, start as Int64 = 0 ) as std.numeric.ParseResult where T is Float64 or T is Float32
		pre( start >= 0 and start <= view.size( ), "start {} out of range for size {}", start, view.size( ) )
		if view.is_empty( ) then
			return std.numeric.__FromUnits( Byte[0], value, 0 )
		endif
		return std.numeric.__FromUnits( std.sys.view( Byte, view.__Data( ), view.size( ) ), value, start )
	endfunction

	unsafe function from_chars( of T )( readonly view as MutableView( of Byte[] ), value as T mutable, start as Int64 = 0, base as Int64 = 10 ) as std.numeric.ParseResult where T is Int8 or T is Int16 or T is Int32 or T is Int64 or T is Int128 or T is UInt8 or T is UInt16 or T is UInt32 or T is UInt64 or T is UInt128
		pre( start >= 0 and start <= view.size( ), "start {} out of range for size {}", start, view.size( ) )
		pre( base >= 2 and base <= 36, "base {} out of range (2 to 36)", base )
		if view.is_empty( ) then
			return std.numeric.__FromUnits( Byte[0], value, 0, base )
		endif
		return std.numeric.__FromUnits( std.sys.view( Byte, view.__Data( ), view.size( ) ), value, start, base )
	endfunction

	' A class reads and writes itself as a number with methods of its own:
	'
	'   function from_chars( units, start as Int64 = 0 ) as std.numeric.ParseResult
	'   function to_chars( units mutable, start as Int64 = 0 ) as std.numeric.FormatResult
	'
	' from_chars and to_chars call them when they work with those arguments, and
	' pass them any further ones

	' Whether a T has a from_chars for units of type U
	function __ParsesItself( T as Type const, U as Type const ) as Boolean
		return std.refl.is_valid( std.refl.value( T ).from_chars( std.refl.value( U ) ) ) and std.refl.is_valid( std.refl.value( T ).from_chars( std.refl.value( U ), 0 ) )
	endfunction

	function from_chars( readonly text as String, value mutable ) as std.numeric.ParseResult where std.numeric.__ParsesItself( std.refl.typeof( value ), Char8[] )
		return text.__FromCharsHook( value, 0 )
	endfunction

	' start is in Chars
	function from_chars( readonly text as String, value mutable, start as Int64, readonly ...args ) as std.numeric.ParseResult where std.numeric.__ParsesItself( std.refl.typeof( value ), Char8[] )
		return text.__FromCharsHook( value, start, ...args )
	endfunction

	function from_chars( readonly units as Char8[], value mutable, readonly ...args ) as std.numeric.ParseResult where std.numeric.__ParsesItself( std.refl.typeof( value ), Char8[] )
		return value.from_chars( units, ...args )
	endfunction

	function from_chars( readonly bytes as Byte[], value mutable, readonly ...args ) as std.numeric.ParseResult where std.numeric.__ParsesItself( std.refl.typeof( value ), Byte[] )
		return value.from_chars( bytes, ...args )
	endfunction

	unsafe function from_chars( readonly view as View( of Char8[] ), value mutable, readonly ...args ) as std.numeric.ParseResult where std.numeric.__ParsesItself( std.refl.typeof( value ), Char8[] )
		if view.is_empty( ) then
			return value.from_chars( Char8[0], ...args )
		endif
		return value.from_chars( std.sys.view( Char8, view.__Data( ), view.size( ) ), ...args )
	endfunction

	unsafe function from_chars( readonly view as MutableView( of Char8[] ), value mutable, ...args ) as std.numeric.ParseResult where std.numeric.__ParsesItself( std.refl.typeof( value ), Char8[] )
		if view.is_empty( ) then
			return value.from_chars( Char8[0], ...args )
		endif
		return value.from_chars( std.sys.view( Char8, view.__Data( ), view.size( ) ), ...args )
	endfunction

	unsafe function from_chars( readonly view as View( of Byte[] ), value mutable, ...args ) as std.numeric.ParseResult where std.numeric.__ParsesItself( std.refl.typeof( value ), Byte[] )
		if view.is_empty( ) then
			return value.from_chars( Byte[0], ...args )
		endif
		return value.from_chars( std.sys.view( Byte, view.__Data( ), view.size( ) ), ...args )
	endfunction

	unsafe function from_chars( readonly view as MutableView( of Byte[] ), value mutable, ...args ) as std.numeric.ParseResult where std.numeric.__ParsesItself( std.refl.typeof( value ), Byte[] )
		if view.is_empty( ) then
			return value.from_chars( Byte[0], ...args )
		endif
		return value.from_chars( std.sys.view( Byte, view.__Data( ), view.size( ) ), ...args )
	endfunction

	function to_chars( units as Char8[] mutable, value, readonly ...args ) as std.numeric.FormatResult where std.refl.is_valid( value.to_chars( units ) ) and std.refl.is_valid( value.to_chars( units, 0 ) )
		return value.to_chars( units, ...args )
	endfunction

	function to_chars( bytes as Byte[] mutable, value, readonly ...args ) as std.numeric.FormatResult where std.refl.is_valid( value.to_chars( bytes ) ) and std.refl.is_valid( value.to_chars( bytes, 0 ) )
		return value.to_chars( bytes, ...args )
	endfunction

	function to_chars( view as MutableView( of Char8[] ), value, readonly ...args ) as std.numeric.FormatResult where std.refl.is_valid( value.to_chars( view ) ) and std.refl.is_valid( value.to_chars( view, 0 ) )
		return value.to_chars( view, ...args )
	endfunction

	function to_chars( readonly view as MutableView( of Byte[] ), value, ...args ) as std.numeric.FormatResult where std.refl.is_valid( value.to_chars( view ) ) and std.refl.is_valid( value.to_chars( view, 0 ) )
		return value.to_chars( view, ...args )
	endfunction

	function __RefuseHook( readonly name as String, readonly type_name as String ) as Boolean
		std.compile_error( "std.numeric." + name + " needs " + type_name + "." + name + " to work as " + name + "( units ) and as " + name + "( units, start ).  Give start a default value" )
		return true
	endfunction

	' A class with only one of the two ways to call its method is told what is
	' missing
	function from_chars( readonly input, value mutable, readonly ...args ) as std.numeric.ParseResult where ( std.refl.is_valid( value.from_chars( Char8[0] ) ) or std.refl.is_valid( value.from_chars( Char8[0], 0 ) ) ) and not std.numeric.__ParsesItself( std.refl.typeof( value ), Char8[] )
		alias Kind = std.refl.typeof( value )
		const refused = std.numeric.__RefuseHook( "from_chars", std.refl.typename( Kind ) )
		return std.numeric.ParseResult( )
	endfunction

	function to_chars( units mutable, readonly value, readonly ...args ) as std.numeric.FormatResult where ( std.refl.is_valid( value.to_chars( units ) ) or std.refl.is_valid( value.to_chars( units, 0 ) ) ) and not ( std.refl.is_valid( value.to_chars( units ) ) and std.refl.is_valid( value.to_chars( units, 0 ) ) )
		alias Kind = std.refl.typeof( value )
		const refused = std.numeric.__RefuseHook( "to_chars", std.refl.typename( Kind ) )
		return std.numeric.FormatResult( 0, std.numeric.FormatResult.buffer_too_small )
	endfunction

	' Whether unit can be in a number, including inf, nan and nan(1)
	function __InNumber( unit as Char8 ) as Boolean
		var c = unit as UInt8 as Int64
		return ( c >= 48 and c <= 57 ) or ( c >= 65 and c <= 90 ) or ( c >= 97 and c <= 122 ) or c = 43 or c = 45 or c = 46 or c = 95 or c = 40 or c = 41
	endfunction

	' units is a Char8[] or a Byte[]
	function __FromUnits( readonly units, value mutable, start as Int64, base as Int64 = 10 ) as std.numeric.ParseResult
		pre( start >= 0 and start <= units.size( ), "start {} out of range for size {}", start, units.size( ) )
		return std.numeric.__ParseNumber( units, value, start, base )
	endfunction

	unsafe function __ParseNumber( readonly units as Char8[], value as Float64 mutable, start as Int64, base as Int64 = 10 ) as std.numeric.ParseResult
		return std.__from_chars_fp.parse_float( std.sys.handle_of( units ), units.size( ), start, value, std.__from_chars_fp.CharsSpelling( ) )
	endfunction

	unsafe function __ParseNumber( readonly units as Char8[], value as Float32 mutable, start as Int64, base as Int64 = 10 ) as std.numeric.ParseResult
		return std.__from_chars_fp.parse_float( std.sys.handle_of( units ), units.size( ), start, value, std.__from_chars_fp.CharsSpelling( ) )
	endfunction

	unsafe function __ParseNumber( readonly units as Byte[], value as Float64 mutable, start as Int64, base as Int64 = 10 ) as std.numeric.ParseResult
		return std.__from_chars_fp.parse_float( std.sys.handle_of( units ), units.size( ), start, value, std.__from_chars_fp.CharsSpelling( ) )
	endfunction

	unsafe function __ParseNumber( readonly units as Byte[], value as Float32 mutable, start as Int64, base as Int64 = 10 ) as std.numeric.ParseResult
		return std.__from_chars_fp.parse_float( std.sys.handle_of( units ), units.size( ), start, value, std.__from_chars_fp.CharsSpelling( ) )
	endfunction

	' A float spelled as JSON allows, from the start of view.  count is 0 when
	' there is no such number there
	unsafe function __FromJsonFloat( of T )( readonly view as View( of Byte[] ), value as T mutable ) as std.numeric.ParseResult where T is Float64 or T is Float32
		return std.__from_chars_fp.parse_float( view.__Data( ), view.size( ), 0, value, std.__from_chars_fp.JsonSpelling( ) )
	endfunction

	const __DigitValue = {
		255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255,
		255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255,
		255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255,
		0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 255, 255, 255, 255, 255, 255,
		255, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20, 21, 22, 23, 24,
		25, 26, 27, 28, 29, 30, 31, 32, 33, 34, 35, 255, 255, 255, 255, 255,
		255, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20, 21, 22, 23, 24,
		25, 26, 27, 28, 29, 30, 31, 32, 33, 34, 35, 255, 255, 255, 255, 255,
		255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255,
		255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255,
		255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255,
		255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255,
		255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255,
		255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255,
		255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255,
		255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255
	} as UInt8[const 256]

	const __IntPow10 = {
		1u, 10u, 100u, 1000u, 10000u, 100000u, 1000000u, 10000000u
	} as UInt64[const 8]

	unsafe function __LoadUpToEight( raw as Handle, at as Int64, n as Int64 ) as UInt64
		if n >= 4 then
			var lo = std.__from_chars_fp.load_u32( raw, at ) as UInt64
			var hi = std.__from_chars_fp.load_u32( raw, at + n - 4 ) as UInt64
			return lo | hi.shl_wrapped( 8 * ( n - 4 ) )
		endif
		var b0 = std.__from_chars_fp.load_u8( raw, at ) as UInt64
		var half = n >> 1
		var b1 = std.__from_chars_fp.load_u8( raw, at + half ) as UInt64
		var b2 = std.__from_chars_fp.load_u8( raw, at + n - 1 ) as UInt64
		return b0 | b1.shl_wrapped( 8 * half ) | b2.shl_wrapped( 8 * ( n - 1 ) )
	endfunction

	function __ParseEightDigitValues( val as UInt64 ) as UInt64
		const mask = &H000000ff000000ffu
		const mul1 = &H000f424000000064u
		const mul2 = &H0000271000000001u
		var v = val.mul_wrapped( 10u ).add_wrapped( val >> 8 )
		return ( ( v & mask ).mul_wrapped( mul1 ).add_wrapped( ( ( v >> 16 ) & mask ).mul_wrapped( mul2 ) ) ) >> 32
	endfunction

	unsafe function __CheckU64Overflow( raw as Handle, start_digits as Int64, stop as Int64, acc as UInt64 ) as Boolean
		const ms = 10000000000000000000u
		var p = start_digits
		while p < stop and std.__from_chars_fp.load_u8( raw, p ) = ( 48 as UInt8 )
			p += 1
		wend
		var sig_count = stop - p
		if sig_count > 20 then
			return true
		endif
		if sig_count = 20 then
			var lead = std.__from_chars_fp.load_u8( raw, p ).sub_wrapped( 48 as UInt8 ) as UInt64
			if lead > 1u or ( lead = 1u and acc < ms ) then
				return true
			endif
		endif
		return false
	endfunction

	' Generic base 2..36 integer parser (also handles base 10 for Int128/UInt128)
	unsafe function __ParseIntBase( raw as Handle, size as Int64, start as Int64, value mutable, base as Int64 ) as std.numeric.ParseResult
		alias Kind = std.refl.typeof( value )
		var zero = 0 as Kind
		var radix = base as Kind
		var base_u8 = base as UInt8
		var at = start
		var negative = false
		if Kind.Min < zero and at < size then
			if std.__from_chars_fp.load_u8( raw, at ) = ( 45 as UInt8 ) then
				negative = true
				at += 1
			endif
		endif
		var first = at
		var result = zero
		var fits = true
		while at < size
			var d = std.numeric.__DigitValue[std.__from_chars_fp.load_u8( raw, at ) as Int64]
			if d >= base_u8 then
				break
			endif
			if fits then
				var digit = d as Kind
				if mul_overflows( result, radix ) then
					fits = false
				else
					result = result * radix
					if negative then
						fits = not sub_overflows( result, digit )
						result = result.sub_wrapped( digit )
					else
						fits = not add_overflows( result, digit )
						result = result.add_wrapped( digit )
					endif
				endif
			endif
			at += 1
		wend
		if at = first then
			return std.numeric.ParseResult( 0, std.numeric.ParseResult.not_a_number )
		endif
		if not fits then
			return std.numeric.ParseResult( at - start, std.numeric.ParseResult.out_of_range )
		endif
		value = result
		return std.numeric.ParseResult( at - start, std.numeric.ParseResult.parsed )
	endfunction

	' Integers
	unsafe function __ParseNumber( readonly units, value mutable, start as Int64, base as Int64 = 10 ) as std.numeric.ParseResult
		alias Kind = std.refl.typeof( value )
		var size = units.size( )
		var raw = std.sys.handle_of( units )

		if base <> 10 or Kind is Int128 or Kind is UInt128 then
			return std.numeric.__ParseIntBase( raw, size, start, value, base )
		endif

		if start >= size then
			return std.numeric.ParseResult( 0, std.numeric.ParseResult.not_a_number )
		endif

		var at = start
		var neg = 0u
		if Kind.Min < ( 0 as Kind ) then
			if std.__from_chars_fp.load_u8( raw, at ) = ( 45 as UInt8 ) then
				neg = 1u
				at += 1
			endif
		endif

		var start_digits = at
		var acc = 0u
		if at < size then
			var left = size - at
			var chunk = 0u
			if left >= 8 then
				chunk = std.__from_chars_fp.load_u64( raw, at )
			else
				chunk = std.numeric.__LoadUpToEight( raw, at, left )
			endif
			while true
				var values = chunk.sub_wrapped( &H3030303030303030u )
				var non_digits = ( chunk.add_wrapped( &H4646464646464646u ) | values ) & &H8080808080808080u
				if non_digits <> 0u then
					var n = ( non_digits.count_trailing_zeros( ) >> 3 ) as Int64
					acc = acc.mul_wrapped( std.numeric.__IntPow10[n] ).add_wrapped( std.numeric.__ParseEightDigitValues( values.shl_wrapped( 56 - 8 * n ) << 8 ) )
					at += n
					break
				endif
				acc = acc.mul_wrapped( 100000000u ).add_wrapped( std.numeric.__ParseEightDigitValues( values ) )
				at += 8
				if at >= size or std.__from_chars_fp.load_u8( raw, at ).sub_wrapped( 48 as UInt8 ) > ( 9 as UInt8 ) then
					break
				endif
				left = size - at
				if left >= 8 then
					chunk = std.__from_chars_fp.load_u64( raw, at )
				else
					chunk = std.__from_chars_fp.load_u64( raw, size - 8 ).shr_wrapped( 56 - 8 * left ) >> 8
				endif
			wend
		endif
		if at = start_digits then
			return std.numeric.ParseResult( 0, std.numeric.ParseResult.not_a_number )
		endif

		var count = at - start
		var digit_count = at - start_digits
		const ms = 10000000000000000000u
		if digit_count >= 19 then
			var not_one = 0
			if std.__from_chars_fp.load_u8( raw, start_digits ) <> ( 49 as UInt8 ) then
				not_one = 1
			endif
			if digit_count + not_one > 20 or ( ( digit_count >= 20 ) <> ( acc >= ms ) ) then
				if std.numeric.__CheckU64Overflow( raw, start_digits, at, acc ) then
					return std.numeric.ParseResult( count, std.numeric.ParseResult.out_of_range )
				endif
			endif
		endif

		if not ( Kind is UInt64 ) then
			var limit = ( Kind.Max as UInt64 ) + neg
			if acc > limit then
				return std.numeric.ParseResult( count, std.numeric.ParseResult.out_of_range )
			endif
		endif

		if Kind.Min < ( 0 as Kind ) then
			var neg_mask = 0u.sub_wrapped( neg )
			value = Kind.from_wrapped( ( acc ^ neg_mask ).sub_wrapped( neg_mask ) )
		else
			value = Kind.from_wrapped( acc )
		endif
		return std.numeric.ParseResult( count, std.numeric.ParseResult.parsed )
	endfunction

	' The shortest correctly rounded decimal representation of a floating-point
	' number: (negative ? -1 : 1) * significand * 10**exponent, with trailing
	' zeros removed from significand.  For non-finite values, exponent is
	' nonfinite_exponent (significand = 0 for infinity, <> 0 for NaN)
	class Decimal
		const nonfinite_exponent = Int64.Max

		var significand = 0u
		var exponent = 0
		var negative = false

		function Decimal( )
		endfunction

		function Decimal( significand as UInt64, exponent as Int64, negative as Boolean )
			self.significand = significand
			self.exponent = exponent
			self.negative = negative
		endfunction

		function is_finite( ) as Boolean
			return exponent <> nonfinite_exponent
		endfunction

		function is_nan( ) as Boolean
			return exponent = nonfinite_exponent and significand <> 0u
		endfunction

		function is_infinite( ) as Boolean
			return exponent = nonfinite_exponent and significand = 0u
		endfunction
	endclass

	' Converts value to its shortest correctly rounded decimal representation
	function to_decimal( value as Float64 ) as std.numeric.Decimal
		var bits = std.bit_cast( UInt64, value )
		var negative = ( bits >> 63 ) <> 0u
		var raw_exp = ( ( bits >> 52 ) & &H7ffu ) as Int64
		var bin_sig = bits & &Hfffffffffffffu
		if raw_exp = 2047 then
			if bin_sig <> 0u then
				return std.numeric.Decimal( bin_sig, std.numeric.Decimal.nonfinite_exponent, false )
			endif
			return std.numeric.Decimal( 0u, std.numeric.Decimal.nonfinite_exponent, negative )
		endif
		if raw_exp = 0 and bin_sig = 0u then
			return std.numeric.Decimal( 0u, 0, negative )
		endif
		var dec as std.__zmij.ShortestDec
		if raw_exp = 0 then
			dec = std.__zmij.to_decimal_double( bin_sig, 1, true )
		else
			dec = std.__zmij.to_decimal_double( bin_sig | ( 1u << 52 ), raw_exp, bin_sig <> 0u )
		endif
		var ld = 0u
		if dec.has_last_digit then
			ld = dec.last_digit as UInt64
		endif
		var sig = dec.sig * 10u + ld
		var exp = dec.exp
		if sig % 100000000u = 0u then
			sig = sig / 100000000u
			exp += 8
		endif
		while sig % 10u = 0u
			sig = sig / 10u
			exp += 1
		wend
		return std.numeric.Decimal( sig, exp, negative )
	endfunction

	function to_decimal( value as Float32 ) as std.numeric.Decimal
		var bits = std.bit_cast( UInt32, value ) as UInt64
		var negative = ( bits >> 31 ) <> 0u
		var raw_exp = ( ( bits >> 23 ) & &Hffu ) as Int64
		var bin_sig = bits & &H7fffffu
		if raw_exp = 255 then
			if bin_sig <> 0u then
				return std.numeric.Decimal( bin_sig, std.numeric.Decimal.nonfinite_exponent, false )
			endif
			return std.numeric.Decimal( 0u, std.numeric.Decimal.nonfinite_exponent, negative )
		endif
		if raw_exp = 0 and bin_sig = 0u then
			return std.numeric.Decimal( 0u, 0, negative )
		endif
		var dec as std.__zmij.ShortestDec
		if raw_exp = 0 then
			dec = std.__zmij.to_decimal_float( bin_sig, 1, true )
		else
			dec = std.__zmij.to_decimal_float( bin_sig | ( 1u << 23 ), raw_exp, bin_sig <> 0u )
		endif
		var ld = 0u
		if dec.has_last_digit then
			ld = dec.last_digit as UInt64
		endif
		var sig = dec.sig * 10u + ld
		var exp = dec.exp
		while sig % 10u = 0u
			sig = sig / 10u
			exp += 1
		wend
		return std.numeric.Decimal( sig, exp, negative )
	endfunction

	' Floating-point formatting style for to_chars
	enum CharsFormat
		general
		fixed
		scientific
	endenum

	' What to_chars did
	class FormatResult
		const written = 0
		const buffer_too_small = 1

		' How many elements were written from start on.  0 when they did not fit
		var count = 0
		' One of the constants above
		var status = 0

		function FormatResult( )
		endfunction

		function FormatResult( count as Int64, status as Int64 )
			self.count = count
			self.status = status
		endfunction

		function ok( ) as Boolean
			return status = written
		endfunction
	endclass

	function __FormatKind( format as std.numeric.CharsFormat ) as Int64
		if format = std.numeric.CharsFormat.fixed then
			return 1
		elseif format = std.numeric.CharsFormat.scientific then
			return 2
		endif
		return 0
	endfunction

	unsafe function __WriteDoubleShortestGenHandle( dst as Handle, limit as Int64, value as Float64 ) as std.numeric.FormatResult
		if limit >= 33 then
			return std.numeric.FormatResult( std.__zmij.write_double_shortest_gen( std.sys.mutable_view( Char8, dst, limit ), value ), std.numeric.FormatResult.written )
		endif
		var n = std.__zmij.write_double_shortest_small( std.sys.mutable_view( Char8, dst, limit ), value, false )
		if n < 0 then
			return std.numeric.FormatResult( 0, std.numeric.FormatResult.buffer_too_small )
		endif
		return std.numeric.FormatResult( n, std.numeric.FormatResult.written )
	endfunction

	unsafe function __WriteFloatShortestGenHandle( dst as Handle, limit as Int64, value as Float32 ) as std.numeric.FormatResult
		if limit >= 24 then
			return std.numeric.FormatResult( std.__zmij.write_float_shortest_gen( std.sys.mutable_view( Char8, dst, limit ), value ), std.numeric.FormatResult.written )
		endif
		var n = std.__zmij.write_float_shortest_small( std.sys.mutable_view( Char8, dst, limit ), value, false )
		if n < 0 then
			return std.numeric.FormatResult( 0, std.numeric.FormatResult.buffer_too_small )
		endif
		return std.numeric.FormatResult( n, std.numeric.FormatResult.written )
	endfunction

	' Writes value into units (or bytes) starting at start, without using the
	' locale.  A start past the end is a precondition violation.  When the
	' result does not fit in the remaining elements, ok() is false and status is
	' buffer_too_small
	unsafe function to_chars( units as Char8[] mutable, value as Float64, start as Int64 = 0 ) as std.numeric.FormatResult
		pre( start >= 0 and start <= units.size( ), "start {} out of range for size {}", start, units.size( ) )
		return std.numeric.__WriteDoubleShortestGenHandle( std.sys.offset( std.sys.handle_to( units ), start ), units.size( ) - start, value )
	endfunction

	unsafe function to_chars( units as Char8[] mutable, value as Float32, start as Int64 = 0 ) as std.numeric.FormatResult
		pre( start >= 0 and start <= units.size( ), "start {} out of range for size {}", start, units.size( ) )
		return std.numeric.__WriteFloatShortestGenHandle( std.sys.offset( std.sys.handle_to( units ), start ), units.size( ) - start, value )
	endfunction

	unsafe function to_chars( bytes as Byte[] mutable, value as Float64, start as Int64 = 0 ) as std.numeric.FormatResult
		pre( start >= 0 and start <= bytes.size( ), "start {} out of range for size {}", start, bytes.size( ) )
		return std.numeric.__WriteDoubleShortestGenHandle( std.sys.offset( std.sys.handle_to( bytes ), start ), bytes.size( ) - start, value )
	endfunction

	unsafe function to_chars( bytes as Byte[] mutable, value as Float32, start as Int64 = 0 ) as std.numeric.FormatResult
		pre( start >= 0 and start <= bytes.size( ), "start {} out of range for size {}", start, bytes.size( ) )
		return std.numeric.__WriteFloatShortestGenHandle( std.sys.offset( std.sys.handle_to( bytes ), start ), bytes.size( ) - start, value )
	endfunction

	unsafe function to_chars( units as Char8[] mutable, value as Float64, format as std.numeric.CharsFormat, precision as Int64 = -1, start as Int64 = 0 ) as std.numeric.FormatResult
		pre( start >= 0 and start <= units.size( ), "start {} out of range for size {}", start, units.size( ) )
		var limit = units.size( ) - start
		var n = std.__zmij.write_double_to_handle( std.sys.offset( std.sys.handle_to( units ), start ), limit, value, std.numeric.__FormatKind( format ), precision )
		if n < 0 then
			return std.numeric.FormatResult( 0, std.numeric.FormatResult.buffer_too_small )
		endif
		return std.numeric.FormatResult( n, std.numeric.FormatResult.written )
	endfunction

	unsafe function to_chars( units as Char8[] mutable, value as Float32, format as std.numeric.CharsFormat, precision as Int64 = -1, start as Int64 = 0 ) as std.numeric.FormatResult
		pre( start >= 0 and start <= units.size( ), "start {} out of range for size {}", start, units.size( ) )
		var limit = units.size( ) - start
		var n = std.__zmij.write_float_to_handle( std.sys.offset( std.sys.handle_to( units ), start ), limit, value, std.numeric.__FormatKind( format ), precision )
		if n < 0 then
			return std.numeric.FormatResult( 0, std.numeric.FormatResult.buffer_too_small )
		endif
		return std.numeric.FormatResult( n, std.numeric.FormatResult.written )
	endfunction

	unsafe function to_chars( bytes as Byte[] mutable, value as Float64, format as std.numeric.CharsFormat, precision as Int64 = -1, start as Int64 = 0 ) as std.numeric.FormatResult
		pre( start >= 0 and start <= bytes.size( ), "start {} out of range for size {}", start, bytes.size( ) )
		var limit = bytes.size( ) - start
		var n = std.__zmij.write_double_to_handle( std.sys.offset( std.sys.handle_to( bytes ), start ), limit, value, std.numeric.__FormatKind( format ), precision )
		if n < 0 then
			return std.numeric.FormatResult( 0, std.numeric.FormatResult.buffer_too_small )
		endif
		return std.numeric.FormatResult( n, std.numeric.FormatResult.written )
	endfunction

	unsafe function to_chars( bytes as Byte[] mutable, value as Float32, format as std.numeric.CharsFormat, precision as Int64 = -1, start as Int64 = 0 ) as std.numeric.FormatResult
		pre( start >= 0 and start <= bytes.size( ), "start {} out of range for size {}", start, bytes.size( ) )
		var limit = bytes.size( ) - start
		var n = std.__zmij.write_float_to_handle( std.sys.offset( std.sys.handle_to( bytes ), start ), limit, value, std.numeric.__FormatKind( format ), precision )
		if n < 0 then
			return std.numeric.FormatResult( 0, std.numeric.FormatResult.buffer_too_small )
		endif
		return std.numeric.FormatResult( n, std.numeric.FormatResult.written )
	endfunction

	' Fast decimal integer formatting using jeaiii's method (from daw_json_link)
	unsafe function __WriteLeadDigits( dst as Handle, lead as UInt64 ) as Int64
		if lead < 10u then
			std.sys.store( dst, ( 48u + lead ) as Char8 )
			return 1
		endif
		std.sys.store( dst, std.__zmij.digits2[lead as Int64] )
		return 2
	endfunction

	unsafe function __Write8Digits( dst as Handle, value as UInt64 )
		const magic = 2251799815u
		var t = ( ( magic * value ) >> 19 ) + 4u
		std.sys.store( dst, std.__zmij.digits2[( t >> 32 ) as Int64] )
		t = 100u * ( t & &Hffffffffu )
		std.sys.store( std.sys.offset( dst, 2 ), std.__zmij.digits2[( t >> 32 ) as Int64] )
		t = 100u * ( t & &Hffffffffu )
		std.sys.store( std.sys.offset( dst, 4 ), std.__zmij.digits2[( t >> 32 ) as Int64] )
		t = 100u * ( t & &Hffffffffu )
		std.sys.store( std.sys.offset( dst, 6 ), std.__zmij.digits2[( t >> 32 ) as Int64] )
	endfunction

	unsafe function __WriteShortUnsigned( dst as Handle, value as UInt64 ) as Int64
		if value < 100u then
			return std.numeric.__WriteLeadDigits( dst, value )
		endif
		if value < 10000u then
			var t = 42949673u * value
			var pos = std.numeric.__WriteLeadDigits( dst, t >> 32 )
			t = 100u * ( t & &Hffffffffu )
			std.sys.store( std.sys.offset( dst, pos ), std.__zmij.digits2[( t >> 32 ) as Int64] )
			return pos + 2
		endif
		if value < 1000000u then
			var t = 429497u * value
			var pos = std.numeric.__WriteLeadDigits( dst, t >> 32 )
			t = 100u * ( t & &Hffffffffu )
			std.sys.store( std.sys.offset( dst, pos ), std.__zmij.digits2[( t >> 32 ) as Int64] )
			t = 100u * ( t & &Hffffffffu )
			std.sys.store( std.sys.offset( dst, pos + 2 ), std.__zmij.digits2[( t >> 32 ) as Int64] )
			return pos + 4
		endif
		var t = ( ( 2251799815u * value ) >> 19 ) + 4u
		var pos = std.numeric.__WriteLeadDigits( dst, t >> 32 )
		t = 100u * ( t & &Hffffffffu )
		std.sys.store( std.sys.offset( dst, pos ), std.__zmij.digits2[( t >> 32 ) as Int64] )
		t = 100u * ( t & &Hffffffffu )
		std.sys.store( std.sys.offset( dst, pos + 2 ), std.__zmij.digits2[( t >> 32 ) as Int64] )
		t = 100u * ( t & &Hffffffffu )
		std.sys.store( std.sys.offset( dst, pos + 4 ), std.__zmij.digits2[( t >> 32 ) as Int64] )
		return pos + 6
	endfunction

	unsafe function __WriteUInt64DecRaw( dst as Handle, value as UInt64 ) as Int64
		if value < 100000000u then
			return std.numeric.__WriteShortUnsigned( dst, value )
		endif
		if value >= 10000000000000000u then
			var top = value / 10000000000000000u
			var low16 = value - top * 10000000000000000u
			var hi8 = low16 / 100000000u
			var pos = std.numeric.__WriteShortUnsigned( dst, top )
			std.numeric.__Write8Digits( std.sys.offset( dst, pos ), hi8 )
			std.numeric.__Write8Digits( std.sys.offset( dst, pos + 8 ), low16 - hi8 * 100000000u )
			return pos + 16
		endif
		var hi = value / 100000000u
		var pos = std.numeric.__WriteShortUnsigned( dst, hi )
		std.numeric.__Write8Digits( std.sys.offset( dst, pos ), value - hi * 100000000u )
		return pos + 8
	endfunction

	unsafe function __WriteUInt128DecRaw( dst as Handle, value as UInt128 ) as Int64
		if value <= ( UInt64.Max as UInt128 ) then
			return std.numeric.__WriteUInt64DecRaw( dst, value as UInt64 )
		endif
		const c16 = UInt128( 10000000000000000 )
		var hi = value / c16
		var lo16 = ( value - hi * c16 ) as UInt64
		var pos as Int64
		if hi >= c16 then
			var top = ( hi / c16 ) as UInt64
			var mid16 = ( hi - ( top as UInt128 ) * c16 ) as UInt64
			pos = std.numeric.__WriteShortUnsigned( dst, top )
			var mhi = mid16 / 100000000u
			std.numeric.__Write8Digits( std.sys.offset( dst, pos ), mhi )
			std.numeric.__Write8Digits( std.sys.offset( dst, pos + 8 ), mid16 - mhi * 100000000u )
			pos += 16
		else
			pos = std.numeric.__WriteUInt64DecRaw( dst, hi as UInt64 )
		endif
		var lhi = lo16 / 100000000u
		std.numeric.__Write8Digits( std.sys.offset( dst, pos ), lhi )
		std.numeric.__Write8Digits( std.sys.offset( dst, pos + 8 ), lo16 - lhi * 100000000u )
		return pos + 16
	endfunction

	unsafe function __WriteUInt64Handle( dst as Handle, limit as Int64, negative as Boolean, value as UInt64, base as Int64 ) as std.numeric.FormatResult
		if base = 10 then
			if limit >= 21 then
				var pos = 0
				if negative then
					std.sys.store( dst, 45 as Char8 )
					pos = 1
				endif
				var n = std.numeric.__WriteUInt64DecRaw( std.sys.offset( dst, pos ), value )
				return std.numeric.FormatResult( pos + n, std.numeric.FormatResult.written )
			endif
			var tmp as Char8[const 24]
			var tdst = std.sys.handle_to( tmp )
			var pos = 0
			if negative then
				std.sys.store( tdst, 45 as Char8 )
				pos = 1
			endif
			var total = pos + std.numeric.__WriteUInt64DecRaw( std.sys.offset( tdst, pos ), value )
			if total > limit then
				return std.numeric.FormatResult( 0, std.numeric.FormatResult.buffer_too_small )
			endif
			var i = 0
			while i < total
				std.sys.store( std.sys.offset( dst, i ), tmp[i] )
				i += 1
			wend
			return std.numeric.FormatResult( total, std.numeric.FormatResult.written )
		endif

		var tmp as Char8[const 66]
		var first = 66
		var b = base as UInt64
		var v = value
		repeat
			first -= 1
			var d = v % b
			if d < 10u then
				tmp[first] = ( 48u + d ) as Char8
			else
				tmp[first] = ( 87u + d ) as Char8
			endif
			v = v / b
		until v = 0u
		if negative then
			first -= 1
			tmp[first] = 45 as Char8
		endif
		var total = 66 - first
		if total > limit then
			return std.numeric.FormatResult( 0, std.numeric.FormatResult.buffer_too_small )
		endif
		var i = 0
		while i < total
			std.sys.store( std.sys.offset( dst, i ), tmp[first + i] )
			i += 1
		wend
		return std.numeric.FormatResult( total, std.numeric.FormatResult.written )
	endfunction

	unsafe function __WriteUInt128Handle( dst as Handle, limit as Int64, negative as Boolean, value as UInt128, base as Int64 ) as std.numeric.FormatResult
		if base = 10 then
			if limit >= 40 then
				var pos = 0
				if negative then
					std.sys.store( dst, 45 as Char8 )
					pos = 1
				endif
				var n = std.numeric.__WriteUInt128DecRaw( std.sys.offset( dst, pos ), value )
				return std.numeric.FormatResult( pos + n, std.numeric.FormatResult.written )
			endif
			var tmp as Char8[const 44]
			var tdst = std.sys.handle_to( tmp )
			var pos = 0
			if negative then
				std.sys.store( tdst, 45 as Char8 )
				pos = 1
			endif
			var total = pos + std.numeric.__WriteUInt128DecRaw( std.sys.offset( tdst, pos ), value )
			if total > limit then
				return std.numeric.FormatResult( 0, std.numeric.FormatResult.buffer_too_small )
			endif
			var i = 0
			while i < total
				std.sys.store( std.sys.offset( dst, i ), tmp[i] )
				i += 1
			wend
			return std.numeric.FormatResult( total, std.numeric.FormatResult.written )
		endif

		var tmp as Char8[const 130]
		var first = 130
		var b = base as UInt128
		var v = value
		repeat
			first -= 1
			var d = ( v % b ) as UInt64
			if d < 10u then
				tmp[first] = ( 48u + d ) as Char8
			else
				tmp[first] = ( 87u + d ) as Char8
			endif
			v = v / b
		until v = ( 0 as UInt128 )
		if negative then
			first -= 1
			tmp[first] = 45 as Char8
		endif
		var total = 130 - first
		if total > limit then
			return std.numeric.FormatResult( 0, std.numeric.FormatResult.buffer_too_small )
		endif
		var i = 0
		while i < total
			std.sys.store( std.sys.offset( dst, i ), tmp[first + i] )
			i += 1
		wend
		return std.numeric.FormatResult( total, std.numeric.FormatResult.written )
	endfunction

	unsafe function __WriteIntHandle( of T )( dst as Handle, limit as Int64, value as T, base as Int64 ) as std.numeric.FormatResult where T is Int8 or T is Int16 or T is Int32 or T is Int64
		if value < ( 0 as T ) then
			return std.numeric.__WriteUInt64Handle( dst, limit, true, value.negate_wrapped( ).as_unsigned( ) as UInt64, base )
		endif
		return std.numeric.__WriteUInt64Handle( dst, limit, false, value as UInt64, base )
	endfunction

	unsafe function __WriteIntHandle( of T )( dst as Handle, limit as Int64, readonly value as T, base as Int64 ) as std.numeric.FormatResult where T is UInt8 or T is UInt16 or T is UInt32 or T is UInt64
		return std.numeric.__WriteUInt64Handle( dst, limit, false, value as UInt64, base )
	endfunction

	unsafe function __WriteIntHandle( dst as Handle, limit as Int64, value as Int128, base as Int64 ) as std.numeric.FormatResult
		if value < ( 0 as Int128 ) then
			return std.numeric.__WriteUInt128Handle( dst, limit, true, value.negate_wrapped( ).as_unsigned( ), base )
		endif
		return std.numeric.__WriteUInt128Handle( dst, limit, false, value as UInt128, base )
	endfunction

	unsafe function __WriteIntHandle( dst as Handle, limit as Int64, value as UInt128, base as Int64 ) as std.numeric.FormatResult
		return std.numeric.__WriteUInt128Handle( dst, limit, false, value, base )
	endfunction

	unsafe function to_chars( of T )( units as Char8[] mutable, readonly value as T, start as Int64 = 0, base as Int64 = 10 ) as std.numeric.FormatResult where T is Int8 or T is Int16 or T is Int32 or T is Int64 or T is Int128 or T is UInt8 or T is UInt16 or T is UInt32 or T is UInt64 or T is UInt128
		pre( start >= 0 and start <= units.size( ), "start {} out of range for size {}", start, units.size( ) )
		pre( base >= 2 and base <= 36, "base {} out of range (2 to 36)", base )
		return std.numeric.__WriteIntHandle( std.sys.offset( std.sys.handle_to( units ), start ), units.size( ) - start, value, base )
	endfunction

	unsafe function to_chars( of T )( bytes as Byte[] mutable, readonly value as T, start as Int64 = 0, base as Int64 = 10 ) as std.numeric.FormatResult where T is Int8 or T is Int16 or T is Int32 or T is Int64 or T is Int128 or T is UInt8 or T is UInt16 or T is UInt32 or T is UInt64 or T is UInt128
		pre( start >= 0 and start <= bytes.size( ), "start {} out of range for size {}", start, bytes.size( ) )
		pre( base >= 2 and base <= 36, "base {} out of range (2 to 36)", base )
		return std.numeric.__WriteIntHandle( std.sys.offset( std.sys.handle_to( bytes ), start ), bytes.size( ) - start, value, base )
	endfunction

	' MutableView overloads (Char8[] and Byte[])
	unsafe function to_chars( readonly view as MutableView( of Char8[] ), value as Float64, start as Int64 = 0 ) as std.numeric.FormatResult
		pre( start >= 0 and start <= view.size( ), "start {} out of range for size {}", start, view.size( ) )
		return std.numeric.__WriteDoubleShortestGenHandle( std.sys.offset( view.__Data( ), start ), view.size( ) - start, value )
	endfunction

	unsafe function to_chars( readonly view as MutableView( of Char8[] ), value as Float32, start as Int64 = 0 ) as std.numeric.FormatResult
		pre( start >= 0 and start <= view.size( ), "start {} out of range for size {}", start, view.size( ) )
		return std.numeric.__WriteFloatShortestGenHandle( std.sys.offset( view.__Data( ), start ), view.size( ) - start, value )
	endfunction

	unsafe function to_chars( readonly view as MutableView( of Byte[] ), value as Float64, start as Int64 = 0 ) as std.numeric.FormatResult
		pre( start >= 0 and start <= view.size( ), "start {} out of range for size {}", start, view.size( ) )
		return std.numeric.__WriteDoubleShortestGenHandle( std.sys.offset( view.__Data( ), start ), view.size( ) - start, value )
	endfunction

	unsafe function to_chars( readonly view as MutableView( of Byte[] ), value as Float32, start as Int64 = 0 ) as std.numeric.FormatResult
		pre( start >= 0 and start <= view.size( ), "start {} out of range for size {}", start, view.size( ) )
		return std.numeric.__WriteFloatShortestGenHandle( std.sys.offset( view.__Data( ), start ), view.size( ) - start, value )
	endfunction

	unsafe function to_chars( readonly view as MutableView( of Char8[] ), value as Float64, format as std.numeric.CharsFormat, precision as Int64 = -1, start as Int64 = 0 ) as std.numeric.FormatResult
		pre( start >= 0 and start <= view.size( ), "start {} out of range for size {}", start, view.size( ) )
		var limit = view.size( ) - start
		var n = std.__zmij.write_double_to_handle( std.sys.offset( view.__Data( ), start ), limit, value, std.numeric.__FormatKind( format ), precision )
		if n < 0 then
			return std.numeric.FormatResult( 0, std.numeric.FormatResult.buffer_too_small )
		endif
		return std.numeric.FormatResult( n, std.numeric.FormatResult.written )
	endfunction

	unsafe function to_chars( readonly view as MutableView( of Char8[] ), value as Float32, format as std.numeric.CharsFormat, precision as Int64 = -1, start as Int64 = 0 ) as std.numeric.FormatResult
		pre( start >= 0 and start <= view.size( ), "start {} out of range for size {}", start, view.size( ) )
		var limit = view.size( ) - start
		var n = std.__zmij.write_float_to_handle( std.sys.offset( view.__Data( ), start ), limit, value, std.numeric.__FormatKind( format ), precision )
		if n < 0 then
			return std.numeric.FormatResult( 0, std.numeric.FormatResult.buffer_too_small )
		endif
		return std.numeric.FormatResult( n, std.numeric.FormatResult.written )
	endfunction

	unsafe function to_chars( readonly view as MutableView( of Byte[] ), value as Float64, format as std.numeric.CharsFormat, precision as Int64 = -1, start as Int64 = 0 ) as std.numeric.FormatResult
		pre( start >= 0 and start <= view.size( ), "start {} out of range for size {}", start, view.size( ) )
		var limit = view.size( ) - start
		var n = std.__zmij.write_double_to_handle( std.sys.offset( view.__Data( ), start ), limit, value, std.numeric.__FormatKind( format ), precision )
		if n < 0 then
			return std.numeric.FormatResult( 0, std.numeric.FormatResult.buffer_too_small )
		endif
		return std.numeric.FormatResult( n, std.numeric.FormatResult.written )
	endfunction

	unsafe function to_chars( readonly view as MutableView( of Byte[] ), value as Float32, format as std.numeric.CharsFormat, precision as Int64 = -1, start as Int64 = 0 ) as std.numeric.FormatResult
		pre( start >= 0 and start <= view.size( ), "start {} out of range for size {}", start, view.size( ) )
		var limit = view.size( ) - start
		var n = std.__zmij.write_float_to_handle( std.sys.offset( view.__Data( ), start ), limit, value, std.numeric.__FormatKind( format ), precision )
		if n < 0 then
			return std.numeric.FormatResult( 0, std.numeric.FormatResult.buffer_too_small )
		endif
		return std.numeric.FormatResult( n, std.numeric.FormatResult.written )
	endfunction

	unsafe function to_chars( of T )( readonly view as MutableView( of Char8[] ), readonly value as T, start as Int64 = 0, base as Int64 = 10 ) as std.numeric.FormatResult where T is Int8 or T is Int16 or T is Int32 or T is Int64 or T is Int128 or T is UInt8 or T is UInt16 or T is UInt32 or T is UInt64 or T is UInt128
		pre( start >= 0 and start <= view.size( ), "start {} out of range for size {}", start, view.size( ) )
		pre( base >= 2 and base <= 36, "base {} out of range (2 to 36)", base )
		return std.numeric.__WriteIntHandle( std.sys.offset( view.__Data( ), start ), view.size( ) - start, value, base )
	endfunction

	unsafe function to_chars( of T )( readonly view as MutableView( of Byte[] ), readonly value as T, start as Int64 = 0, base as Int64 = 10 ) as std.numeric.FormatResult where T is Int8 or T is Int16 or T is Int32 or T is Int64 or T is Int128 or T is UInt8 or T is UInt16 or T is UInt32 or T is UInt64 or T is UInt128
		pre( start >= 0 and start <= view.size( ), "start {} out of range for size {}", start, view.size( ) )
		pre( base >= 2 and base <= 36, "base {} out of range (2 to 36)", base )
		return std.numeric.__WriteIntHandle( std.sys.offset( view.__Data( ), start ), view.size( ) - start, value, base )
	endfunction
endnamespace

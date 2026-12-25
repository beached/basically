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
	' std::from_chars does: the longest text that is a number, in decimal, with
	' a - when negative.  A + or a space before it is not part of a number, and
	' the locale is never used.  value is only changed when there is a number
	' that fits its type.  A start past the end is a precondition violation
	function from_chars( text as String, value mutable, start as Int64 = 0 ) as std.numeric.ParseResult
		Pre( start >= 0 and start <= text.size( ), "start {} out of range for size {}", start, text.size( ) )
		return text.__FromChars( value, start )
	endfunction

	function from_chars( units as Char8[], value mutable, start as Int64 = 0 ) as std.numeric.ParseResult
		Pre( start >= 0 and start <= units.size( ), "start {} out of range for size {}", start, units.size( ) )
		return std.numeric.__FromUnits( units, value, start )
	endfunction

	' The bytes are ASCII text
	function from_chars( bytes as Byte[], value mutable, start as Int64 = 0 ) as std.numeric.ParseResult
		Pre( start >= 0 and start <= bytes.size( ), "start {} out of range for size {}", start, bytes.size( ) )
		return std.numeric.__FromUnits( bytes, value, start )
	endfunction

	unsafe function from_chars( view as View( of Char8[] ), value mutable, start as Int64 = 0 ) as std.numeric.ParseResult
		Pre( start >= 0 and start <= view.size( ), "start {} out of range for size {}", start, view.size( ) )
		if view.is_empty( ) then
			return std.numeric.__FromUnits( Char8[0], value, 0 )
		endif
		return std.numeric.__FromUnits( std.sys.view( Char8, view.__Data( ), view.size( ) ), value, start )
	endfunction

	unsafe function from_chars( view as MutableView( of Char8[] ), value mutable, start as Int64 = 0 ) as std.numeric.ParseResult
		Pre( start >= 0 and start <= view.size( ), "start {} out of range for size {}", start, view.size( ) )
		if view.is_empty( ) then
			return std.numeric.__FromUnits( Char8[0], value, 0 )
		endif
		return std.numeric.__FromUnits( std.sys.view( Char8, view.__Data( ), view.size( ) ), value, start )
	endfunction

	unsafe function from_chars( view as View( of Byte[] ), value mutable, start as Int64 = 0 ) as std.numeric.ParseResult
		Pre( start >= 0 and start <= view.size( ), "start {} out of range for size {}", start, view.size( ) )
		if view.is_empty( ) then
			return std.numeric.__FromUnits( Byte[0], value, 0 )
		endif
		return std.numeric.__FromUnits( std.sys.view( Byte, view.__Data( ), view.size( ) ), value, start )
	endfunction

	unsafe function from_chars( view as MutableView( of Byte[] ), value mutable, start as Int64 = 0 ) as std.numeric.ParseResult
		Pre( start >= 0 and start <= view.size( ), "start {} out of range for size {}", start, view.size( ) )
		if view.is_empty( ) then
			return std.numeric.__FromUnits( Byte[0], value, 0 )
		endif
		return std.numeric.__FromUnits( std.sys.view( Byte, view.__Data( ), view.size( ) ), value, start )
	endfunction

	' Whether unit can be in a number, including inf, nan and nan(1)
	function __InNumber( unit as Char8 ) as Boolean
		var c = unit as UInt8 as Int64
		return ( c >= 48 and c <= 57 ) or ( c >= 65 and c <= 90 ) or ( c >= 97 and c <= 122 ) or c = 43 or c = 45 or c = 46 or c = 95 or c = 40 or c = 41
	endfunction

	' units is a Char8[] or a Byte[]
	function __FromUnits( units, value mutable, start as Int64 ) as std.numeric.ParseResult
		Pre( start >= 0 and start <= units.size( ), "start {} out of range for size {}", start, units.size( ) )
		return std.numeric.__ParseNumber( units, value, start )
	endfunction

	unsafe function __ParseNumber( units as Char8[], value as Float64 mutable, start as Int64 ) as std.numeric.ParseResult
		return std.__from_chars_fp.parse_float( std.sys.handle_of( units ), units.size( ), start, value )
	endfunction

	unsafe function __ParseNumber( units as Char8[], value as Float32 mutable, start as Int64 ) as std.numeric.ParseResult
		return std.__from_chars_fp.parse_float( std.sys.handle_of( units ), units.size( ), start, value )
	endfunction

	unsafe function __ParseNumber( units as Byte[], value as Float64 mutable, start as Int64 ) as std.numeric.ParseResult
		return std.__from_chars_fp.parse_float( std.sys.handle_of( units ), units.size( ), start, value )
	endfunction

	unsafe function __ParseNumber( units as Byte[], value as Float32 mutable, start as Int64 ) as std.numeric.ParseResult
		return std.__from_chars_fp.parse_float( std.sys.handle_of( units ), units.size( ), start, value )
	endfunction

	' Integers
	function __ParseNumber( units, value mutable, start as Int64 ) as std.numeric.ParseResult
		alias Kind = std.refl.typeof( value )
		var zero = 0 as Kind
		var ten = 10 as Kind
		var at = start
		var negative = false
		' Only a signed type can have a -
		if Kind.Min < zero and at < units.size( ) then
			if units[at] as UInt8 = 45 as UInt8 then
				negative = true
				at = at + 1
			endif
		endif
		var first = at
		var result = zero
		var fits = true
		while at < units.size( )
			var unit = units[at] as UInt8
			if unit < 48 as UInt8 or unit > 57 as UInt8 then
				break
			endif
			' All of the digits are read, even when they do not fit
			if fits then
				var digit = ( unit - 48 as UInt8 ) as Kind
				if mul_overflows( result, ten ) then
					fits = false
				else
					result = result * ten
					' A negative number is made downwards, as the lowest value has no
					' positive one
					if negative then
						fits = not sub_overflows( result, digit )
						result = result.sub_wrapped( digit )
					else
						fits = not add_overflows( result, digit )
						result = result.add_wrapped( digit )
					endif
				endif
			endif
			at = at + 1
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

	' Writes value into units (or bytes) starting at start, without using the
	' locale.  A start past the end is a precondition violation.  When the
	' result does not fit in the remaining elements, ok() is false and status is
	' buffer_too_small
	unsafe function to_chars( units as Char8[] mutable, value as Float64, start as Int64 = 0 ) as std.numeric.FormatResult
		Pre( start >= 0 and start <= units.size( ), "start {} out of range for size {}", start, units.size( ) )
		var limit = units.size( ) - start
		var n = std.__zmij.write_double_to_handle( std.sys.offset( std.sys.handle_to( units ), start ), limit, value, 0, -1 )
		if n < 0 then
			return std.numeric.FormatResult( 0, std.numeric.FormatResult.buffer_too_small )
		endif
		return std.numeric.FormatResult( n, std.numeric.FormatResult.written )
	endfunction

	unsafe function to_chars( units as Char8[] mutable, value as Float32, start as Int64 = 0 ) as std.numeric.FormatResult
		Pre( start >= 0 and start <= units.size( ), "start {} out of range for size {}", start, units.size( ) )
		var limit = units.size( ) - start
		var n = std.__zmij.write_float_to_handle( std.sys.offset( std.sys.handle_to( units ), start ), limit, value, 0, -1 )
		if n < 0 then
			return std.numeric.FormatResult( 0, std.numeric.FormatResult.buffer_too_small )
		endif
		return std.numeric.FormatResult( n, std.numeric.FormatResult.written )
	endfunction

	unsafe function to_chars( bytes as Byte[] mutable, value as Float64, start as Int64 = 0 ) as std.numeric.FormatResult
		Pre( start >= 0 and start <= bytes.size( ), "start {} out of range for size {}", start, bytes.size( ) )
		var limit = bytes.size( ) - start
		var n = std.__zmij.write_double_to_handle( std.sys.offset( std.sys.handle_to( bytes ), start ), limit, value, 0, -1 )
		if n < 0 then
			return std.numeric.FormatResult( 0, std.numeric.FormatResult.buffer_too_small )
		endif
		return std.numeric.FormatResult( n, std.numeric.FormatResult.written )
	endfunction

	unsafe function to_chars( bytes as Byte[] mutable, value as Float32, start as Int64 = 0 ) as std.numeric.FormatResult
		Pre( start >= 0 and start <= bytes.size( ), "start {} out of range for size {}", start, bytes.size( ) )
		var limit = bytes.size( ) - start
		var n = std.__zmij.write_float_to_handle( std.sys.offset( std.sys.handle_to( bytes ), start ), limit, value, 0, -1 )
		if n < 0 then
			return std.numeric.FormatResult( 0, std.numeric.FormatResult.buffer_too_small )
		endif
		return std.numeric.FormatResult( n, std.numeric.FormatResult.written )
	endfunction

	unsafe function to_chars( units as Char8[] mutable, value as Float64, format as std.numeric.CharsFormat, precision as Int64 = -1, start as Int64 = 0 ) as std.numeric.FormatResult
		Pre( start >= 0 and start <= units.size( ), "start {} out of range for size {}", start, units.size( ) )
		var limit = units.size( ) - start
		var n = std.__zmij.write_double_to_handle( std.sys.offset( std.sys.handle_to( units ), start ), limit, value, std.numeric.__FormatKind( format ), precision )
		if n < 0 then
			return std.numeric.FormatResult( 0, std.numeric.FormatResult.buffer_too_small )
		endif
		return std.numeric.FormatResult( n, std.numeric.FormatResult.written )
	endfunction

	unsafe function to_chars( units as Char8[] mutable, value as Float32, format as std.numeric.CharsFormat, precision as Int64 = -1, start as Int64 = 0 ) as std.numeric.FormatResult
		Pre( start >= 0 and start <= units.size( ), "start {} out of range for size {}", start, units.size( ) )
		var limit = units.size( ) - start
		var n = std.__zmij.write_float_to_handle( std.sys.offset( std.sys.handle_to( units ), start ), limit, value, std.numeric.__FormatKind( format ), precision )
		if n < 0 then
			return std.numeric.FormatResult( 0, std.numeric.FormatResult.buffer_too_small )
		endif
		return std.numeric.FormatResult( n, std.numeric.FormatResult.written )
	endfunction

	unsafe function to_chars( bytes as Byte[] mutable, value as Float64, format as std.numeric.CharsFormat, precision as Int64 = -1, start as Int64 = 0 ) as std.numeric.FormatResult
		Pre( start >= 0 and start <= bytes.size( ), "start {} out of range for size {}", start, bytes.size( ) )
		var limit = bytes.size( ) - start
		var n = std.__zmij.write_double_to_handle( std.sys.offset( std.sys.handle_to( bytes ), start ), limit, value, std.numeric.__FormatKind( format ), precision )
		if n < 0 then
			return std.numeric.FormatResult( 0, std.numeric.FormatResult.buffer_too_small )
		endif
		return std.numeric.FormatResult( n, std.numeric.FormatResult.written )
	endfunction

	unsafe function to_chars( bytes as Byte[] mutable, value as Float32, format as std.numeric.CharsFormat, precision as Int64 = -1, start as Int64 = 0 ) as std.numeric.FormatResult
		Pre( start >= 0 and start <= bytes.size( ), "start {} out of range for size {}", start, bytes.size( ) )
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

	unsafe function __WriteIntHandle( of T )( dst as Handle, limit as Int64, value as T, base as Int64 ) as std.numeric.FormatResult where T is UInt8 or T is UInt16 or T is UInt32 or T is UInt64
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

	unsafe function to_chars( of T )( units as Char8[] mutable, value as T, start as Int64 = 0, base as Int64 = 10 ) as std.numeric.FormatResult where T is Int8 or T is Int16 or T is Int32 or T is Int64 or T is Int128 or T is UInt8 or T is UInt16 or T is UInt32 or T is UInt64 or T is UInt128
		Pre( start >= 0 and start <= units.size( ), "start {} out of range for size {}", start, units.size( ) )
		Pre( base >= 2 and base <= 36, "base {} out of range (2 to 36)", base )
		return std.numeric.__WriteIntHandle( std.sys.offset( std.sys.handle_to( units ), start ), units.size( ) - start, value, base )
	endfunction

	unsafe function to_chars( of T )( bytes as Byte[] mutable, value as T, start as Int64 = 0, base as Int64 = 10 ) as std.numeric.FormatResult where T is Int8 or T is Int16 or T is Int32 or T is Int64 or T is Int128 or T is UInt8 or T is UInt16 or T is UInt32 or T is UInt64 or T is UInt128
		Pre( start >= 0 and start <= bytes.size( ), "start {} out of range for size {}", start, bytes.size( ) )
		Pre( base >= 2 and base <= 36, "base {} out of range (2 to 36)", base )
		return std.numeric.__WriteIntHandle( std.sys.offset( std.sys.handle_to( bytes ), start ), bytes.size( ) - start, value, base )
	endfunction

	' MutableView overloads (Char8[] and Byte[])
	unsafe function to_chars( view as MutableView( of Char8[] ), value as Float64, start as Int64 = 0 ) as std.numeric.FormatResult
		Pre( start >= 0 and start <= view.size( ), "start {} out of range for size {}", start, view.size( ) )
		var limit = view.size( ) - start
		var n = std.__zmij.write_double_to_handle( std.sys.offset( view.__Data( ), start ), limit, value, 0, -1 )
		if n < 0 then
			return std.numeric.FormatResult( 0, std.numeric.FormatResult.buffer_too_small )
		endif
		return std.numeric.FormatResult( n, std.numeric.FormatResult.written )
	endfunction

	unsafe function to_chars( view as MutableView( of Char8[] ), value as Float32, start as Int64 = 0 ) as std.numeric.FormatResult
		Pre( start >= 0 and start <= view.size( ), "start {} out of range for size {}", start, view.size( ) )
		var limit = view.size( ) - start
		var n = std.__zmij.write_float_to_handle( std.sys.offset( view.__Data( ), start ), limit, value, 0, -1 )
		if n < 0 then
			return std.numeric.FormatResult( 0, std.numeric.FormatResult.buffer_too_small )
		endif
		return std.numeric.FormatResult( n, std.numeric.FormatResult.written )
	endfunction

	unsafe function to_chars( view as MutableView( of Byte[] ), value as Float64, start as Int64 = 0 ) as std.numeric.FormatResult
		Pre( start >= 0 and start <= view.size( ), "start {} out of range for size {}", start, view.size( ) )
		var limit = view.size( ) - start
		var n = std.__zmij.write_double_to_handle( std.sys.offset( view.__Data( ), start ), limit, value, 0, -1 )
		if n < 0 then
			return std.numeric.FormatResult( 0, std.numeric.FormatResult.buffer_too_small )
		endif
		return std.numeric.FormatResult( n, std.numeric.FormatResult.written )
	endfunction

	unsafe function to_chars( view as MutableView( of Byte[] ), value as Float32, start as Int64 = 0 ) as std.numeric.FormatResult
		Pre( start >= 0 and start <= view.size( ), "start {} out of range for size {}", start, view.size( ) )
		var limit = view.size( ) - start
		var n = std.__zmij.write_float_to_handle( std.sys.offset( view.__Data( ), start ), limit, value, 0, -1 )
		if n < 0 then
			return std.numeric.FormatResult( 0, std.numeric.FormatResult.buffer_too_small )
		endif
		return std.numeric.FormatResult( n, std.numeric.FormatResult.written )
	endfunction

	unsafe function to_chars( view as MutableView( of Char8[] ), value as Float64, format as std.numeric.CharsFormat, precision as Int64 = -1, start as Int64 = 0 ) as std.numeric.FormatResult
		Pre( start >= 0 and start <= view.size( ), "start {} out of range for size {}", start, view.size( ) )
		var limit = view.size( ) - start
		var n = std.__zmij.write_double_to_handle( std.sys.offset( view.__Data( ), start ), limit, value, std.numeric.__FormatKind( format ), precision )
		if n < 0 then
			return std.numeric.FormatResult( 0, std.numeric.FormatResult.buffer_too_small )
		endif
		return std.numeric.FormatResult( n, std.numeric.FormatResult.written )
	endfunction

	unsafe function to_chars( view as MutableView( of Char8[] ), value as Float32, format as std.numeric.CharsFormat, precision as Int64 = -1, start as Int64 = 0 ) as std.numeric.FormatResult
		Pre( start >= 0 and start <= view.size( ), "start {} out of range for size {}", start, view.size( ) )
		var limit = view.size( ) - start
		var n = std.__zmij.write_float_to_handle( std.sys.offset( view.__Data( ), start ), limit, value, std.numeric.__FormatKind( format ), precision )
		if n < 0 then
			return std.numeric.FormatResult( 0, std.numeric.FormatResult.buffer_too_small )
		endif
		return std.numeric.FormatResult( n, std.numeric.FormatResult.written )
	endfunction

	unsafe function to_chars( view as MutableView( of Byte[] ), value as Float64, format as std.numeric.CharsFormat, precision as Int64 = -1, start as Int64 = 0 ) as std.numeric.FormatResult
		Pre( start >= 0 and start <= view.size( ), "start {} out of range for size {}", start, view.size( ) )
		var limit = view.size( ) - start
		var n = std.__zmij.write_double_to_handle( std.sys.offset( view.__Data( ), start ), limit, value, std.numeric.__FormatKind( format ), precision )
		if n < 0 then
			return std.numeric.FormatResult( 0, std.numeric.FormatResult.buffer_too_small )
		endif
		return std.numeric.FormatResult( n, std.numeric.FormatResult.written )
	endfunction

	unsafe function to_chars( view as MutableView( of Byte[] ), value as Float32, format as std.numeric.CharsFormat, precision as Int64 = -1, start as Int64 = 0 ) as std.numeric.FormatResult
		Pre( start >= 0 and start <= view.size( ), "start {} out of range for size {}", start, view.size( ) )
		var limit = view.size( ) - start
		var n = std.__zmij.write_float_to_handle( std.sys.offset( view.__Data( ), start ), limit, value, std.numeric.__FormatKind( format ), precision )
		if n < 0 then
			return std.numeric.FormatResult( 0, std.numeric.FormatResult.buffer_too_small )
		endif
		return std.numeric.FormatResult( n, std.numeric.FormatResult.written )
	endfunction

	unsafe function to_chars( of T )( view as MutableView( of Char8[] ), value as T, start as Int64 = 0, base as Int64 = 10 ) as std.numeric.FormatResult where T is Int8 or T is Int16 or T is Int32 or T is Int64 or T is Int128 or T is UInt8 or T is UInt16 or T is UInt32 or T is UInt64 or T is UInt128
		Pre( start >= 0 and start <= view.size( ), "start {} out of range for size {}", start, view.size( ) )
		Pre( base >= 2 and base <= 36, "base {} out of range (2 to 36)", base )
		return std.numeric.__WriteIntHandle( std.sys.offset( view.__Data( ), start ), view.size( ) - start, value, base )
	endfunction

	unsafe function to_chars( of T )( view as MutableView( of Byte[] ), value as T, start as Int64 = 0, base as Int64 = 10 ) as std.numeric.FormatResult where T is Int8 or T is Int16 or T is Int32 or T is Int64 or T is Int128 or T is UInt8 or T is UInt16 or T is UInt32 or T is UInt64 or T is UInt128
		Pre( start >= 0 and start <= view.size( ), "start {} out of range for size {}", start, view.size( ) )
		Pre( base >= 2 and base <= 36, "base {} out of range (2 to 36)", base )
		return std.numeric.__WriteIntHandle( std.sys.offset( view.__Data( ), start ), view.size( ) - start, value, base )
	endfunction
endnamespace

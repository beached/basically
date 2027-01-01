' PROVIDES: std.json.SimdReader
' Reads JSON from token to token of an index.  The grammar of what is parsed is
' checked on the entries, so space is never looked at, and each value ends where
' the entry after it says.  A Reader converts the value that reading is at.
' What is skipped is checked only as skip and __skip_object_tail say
namespace std.json
	class SimdReader
		private var index as std.json.__TokenIndex
		private var input as View( of Byte[] )
		private var values as std.json.Reader
		' Where the token that reading is at starts
		private var at = 0
		' Set after [ or {, until the first has_element or has_member
		private var opened = false
		' The number of arrays and objects being read
		private var depth = 0

		const max_depth = 512

		' Whether there was another element when __next_element last looked
		private var another = false

		' A reader of no text, for a class to hold until __set_input
		function SimdReader( )
		endfunction

		' Starts a reader that has read nothing on bytes.  Assigning it a new
		' reader would build one and then copy its index
		function __set_input( bytes as View( of Byte[] ) )
			input = bytes
			values.__set_input( bytes )
			at = index.seek( input, 0 )
		endfunction

		function SimdReader( bytes as View( of Byte[] ) )
			input = bytes
			values.__set_input( bytes )
			at = index.seek( input, 0 )
		endfunction

		function kind( ) as std.json.Kind
			values.seek( at )
			return values.kind( )
		endfunction

		unsafe function __is_null( ) as Boolean
			return at < input.size( ) and std.__from_chars_fp.load_u8( input.__Data( ), at ) = std.json.__ascii.lower_n
		endfunction

		function __ensure( need as Int64 )
			index.ensure_n( input, need )
		endfunction

		private cold function __read_null_slow( )
			values.seek( at )
			values.read_null( )
			end_scalar( )
		endfunction

		private cold function __read_boolean_slow( ) as Boolean
			values.seek( at )
			var result = values.read_boolean( )
			end_scalar( )
			return result
		endfunction

		private cold function __read_number_slow( T as Type const ) as T
			values.seek( at )
			var result = values.read_number( T )
			end_scalar( )
			return result
		endfunction

		unsafe function read_null( )
			var following = std.optimization.inline( index.__peek_unchecked( 1 ) )
			if std.optimization.likely( following - at = 4 and at + 4 <= input.size( ) and std.__from_chars_fp.load_u32( input.__Data( ), at ) = &H6c6c756eu32 ) then
				at = std.optimization.inline( index.__advance_unchecked( 1 ) )
				return
			endif
			__read_null_slow( )
		endfunction

		unsafe function read_boolean( ) as Boolean
			var following = std.optimization.inline( index.__peek_unchecked( 1 ) )
			var len = following - at
			if len = 4 and at + 4 <= input.size( ) then
				if std.optimization.likely( std.__from_chars_fp.load_u32( input.__Data( ), at ) = &H65757274u32 ) then
					at = std.optimization.inline( index.__advance_unchecked( 1 ) )
					return true
				endif
			elseif len = 5 and at + 5 <= input.size( ) then
				if std.optimization.likely( std.__from_chars_fp.load_u8( input.__Data( ), at ) = std.json.__ascii.lower_f and std.__from_chars_fp.load_u32( input.__Data( ), at + 1 ) = &H65736c61u32 ) then
					at = std.optimization.inline( index.__advance_unchecked( 1 ) )
					return false
				endif
			endif
			return __read_boolean_slow( )
		endfunction

		unsafe function read_number( T as Type const ) as T
			when __is_integer( T ) then
				var bounded as T
				if std.optimization.likely( __bounded_integer( bounded ) ) then
					return bounded
				endif
			elsewhen __is_float( T ) then
				if at < input.size( ) then
					var result as T
					var following = std.optimization.inline( index.__peek_unchecked( 1 ) )
					if __bounded_float( input.__Data( ), at, following, result ) then
						at = std.optimization.inline( index.__advance_unchecked( 1 ) )
						return result
					endif
					var parsed = std.__from_chars_fp.parse_float( input.__Data( ), input.size( ), at, result, std.__from_chars_fp.JsonSpelling( ) )
					if parsed.count > 0 and parsed.ok( ) then
						var end = at + parsed.count
						at = std.optimization.inline( index.__advance_unchecked( 1 ) )
						check_end( end, at )
						return result
					endif
				endif
			endwhen
			return __read_number_slow( T )
		endfunction

		' Reads a whole array of a few numbers when the entries show it is one:
		' [, then each number with a , or the ] after it.  Gives false, having
		' read nothing, when they show anything else, for the caller to read it
		' element by element and report what is wrong
		unsafe function __read_numbers( of A )( result as A mutable ) as Boolean
			var count = result.size( )
			index.ensure( input )
			if 2 * count + 1 > std.json.__TokenIndex.headroom or depth = max_depth then
				return false
			endif
			if at >= input.size( ) or ( input[at] as UInt8 ) <> std.json.__ascii.open_bracket then
				return false
			endif
			for n = 0 to count
				var after = index.peek( 2 * n + 2 )
				var wanted = std.json.__ascii.comma
				if n + 1 = count then
					wanted = std.json.__ascii.close_bracket
				endif
				if after >= input.size( ) or ( input[after] as UInt8 ) <> wanted then
					return false
				endif
			next
			alias E = std.refl.elementtype( A )
			when __is_float( E ) then
				var raw = input.__Data( )
				var size = input.size( )
				for n = 0 to count
					var pos = index.peek( 2 * n + 1 )
					var following = index.peek( 2 * n + 2 )
					var val as E
					if not std.optimization.inline( __bounded_float( raw, pos, following, val ) ) then
						var parsed = std.__from_chars_fp.parse_float( raw, size, pos, val, std.__from_chars_fp.JsonSpelling( ) )
						if std.optimization.unlikely( parsed.count = 0 or not parsed.ok( ) ) then
							return false
						endif
						check_end( pos + parsed.count, following )
					endif
					result[n] = val
				next
			else
				for n = 0 to count
					values.seek( index.peek( 2 * n + 1 ) )
					result[n] = values.read_number( E )
					check_end( values.__at( ), index.peek( 2 * n + 2 ) )
				next
			endwhen
			at = index.advance( 2 * count + 1 )
			return true
		endfunction

		' Reads a whole dynamic array of fixed-size float arrays (such as
		' Point[] where Point = Float64[const 2]) in a tight loop.  Returns
		' false without advancing if anything is unexpected so the caller can
		' fall back to element-by-element parsing and report the exact error
		unsafe function __read_fixed_float_arrays( of A )( result as A mutable ) as Boolean
			alias Elem = std.refl.elementtype( A )
			alias Num = std.refl.elementtype( Elem )
			var sample as Elem
			var count = sample.size( )
			var stride = 2 * count + 1
			if stride + 2 > std.json.__TokenIndex.headroom or depth + 1 >= max_depth then
				return false
			endif
			var raw = input.__Data( )
			var size = input.size( )
			if at >= size or std.__from_chars_fp.load_u8( raw, at ) <> std.json.__ascii.open_bracket then
				return false
			endif
			var start_at = at
			at = index.advance( 1 )
			var first = true
			while true
				index.ensure( input )
				if std.optimization.unlikely( at >= size ) then
					result.clear( )
					at = index.seek( input, start_at )
					return false
				endif
				var unit = std.__from_chars_fp.load_u8( raw, at )
				if unit = std.json.__ascii.close_bracket then
					at = index.advance( 1 )
					return true
				endif
				if not first then
					if std.optimization.unlikely( unit <> std.json.__ascii.comma ) then
						result.clear( )
						at = index.seek( input, start_at )
						return false
					endif
					at = index.advance( 1 )
					if std.optimization.unlikely( at >= size ) then
						result.clear( )
						at = index.seek( input, start_at )
						return false
					endif
					unit = std.__from_chars_fp.load_u8( raw, at )
				endif
				first = false
				if std.optimization.unlikely( unit <> std.json.__ascii.open_bracket ) then
					result.clear( )
					at = index.seek( input, start_at )
					return false
				endif
				var item as Elem
				for n = 0 to count
					var after = index.peek( 2 * n + 2 )
					var wanted = std.json.__ascii.comma
					if n + 1 = count then
						wanted = std.json.__ascii.close_bracket
					endif
					if std.optimization.unlikely( after >= size or std.__from_chars_fp.load_u8( raw, after ) <> wanted ) then
						result.clear( )
						at = index.seek( input, start_at )
						return false
					endif
					var pos = index.peek( 2 * n + 1 )
					var val as Num
					if not std.optimization.inline( __bounded_float( raw, pos, after, val ) ) then
						var parsed = std.__from_chars_fp.parse_float( raw, size, pos, val, std.__from_chars_fp.JsonSpelling( ) )
						if std.optimization.unlikely( parsed.count = 0 or not parsed.ok( ) ) then
							result.clear( )
							at = index.seek( input, start_at )
							return false
						endif
						check_end( pos + parsed.count, after )
					endif
					item[n] = val
				next
				at = index.advance( stride )
				result.append( item )
			wend
		endfunction

		' An integer of up to 16 digits with the next entry right after it.  The
		' entry says where it ends, so the 16
		' bytes that end there are converted at once, with those before the number
		' taken as zeros.  Gives false, having read nothing, for anything else,
		' which values then reads or reports
		private unsafe function __bounded_integer( of T )( result as T mutable ) as Boolean
			var following = std.optimization.inline( index.__peek_unchecked( 1 ) )
			if at >= input.size( ) or following < 16 then
				return false
			endif
			var raw = input.__Data( )
			var first = at
			var neg = 0u64
			when T.Min < ( 0 as T ) then
				if std.__from_chars_fp.load_u8( raw, at ) = std.json.__ascii.minus then
					neg = 1u64
					first = at + 1
				endif
			endwhen
			var digits = following - first
			if digits < 1 or digits > 16 or ( digits > 1 and std.__from_chars_fp.load_u8( raw, first ) = std.json.__ascii.digit_0 ) then
				return false
			endif
			readonly var zeros = &H3030303030303030u64
			var high = std.__from_chars_fp.load_u64( raw, following - 16 )
			var low = std.__from_chars_fp.load_u64( raw, following - 8 )
			if digits <= 8 then
				var before = ( 1u64 << ( 8 * ( 8 - digits ) ) ) - 1u64
				low = ( low & ( !before ) ) | ( zeros & before )
				high = zeros
			else
				var before = ( 1u64 << ( 8 * ( 16 - digits ) ) ) - 1u64
				high = ( high & ( !before ) ) | ( zeros & before )
			endif
			var high_values = high.sub_wrapped( zeros )
			var low_values = low.sub_wrapped( zeros )
			' The top bit of each byte that is not a digit
			var wrong = high.add_wrapped( &H4646464646464646u64 ) | high_values | low.add_wrapped( &H4646464646464646u64 ) | low_values
			if ( wrong & &H8080808080808080u64 ) <> 0u64 then
				return false
			endif
			var value = std.numeric.__ParseEightDigitValues( high_values ) * 100000000u64 + std.numeric.__ParseEightDigitValues( low_values )
			when not ( T is UInt64 ) and not ( T is Int64 ) then
				var limit = ( T.Max as UInt64 ) + neg
				if value > limit then
					return false
				endif
			endwhen
			when T.Min < ( 0 as T ) then
				var neg_mask = 0u64.sub_wrapped( neg )
				result = T.from_wrapped( ( value ^ neg_mask ).sub_wrapped( neg_mask ) )
			else
				result = T.from_wrapped( value )
			endwhen
			at = std.optimization.inline( index.__advance_unchecked( 1 ) )
			return true
		endfunction

		const __pow10_u64 = {
			1u64, 10u64, 100u64, 1000u64, 10000u64, 100000u64, 1000000u64, 10000000u64, 100000000u64,
			1000000000u64, 10000000000u64, 100000000000u64, 1000000000000u64, 10000000000000u64,
			100000000000000u64, 1000000000000000u64, 10000000000000000u64,
			100000000000000000u64, 1000000000000000000u64, 10000000000000000000u64
		} as UInt64[const 20]

		' A float with no exponent and the next token right after it:
		' [-]digits[.digits], of up to 19 digits, not counting a 0 before the dot.
		' The fractional part is parsed in SWAR loads ending at following
		private unsafe function __bounded_float( of T )( raw as Handle, pos as Int64, following as Int64, result as T mutable ) as Boolean
			var len = following - pos
			if len < 1 or len > 22 then
				return false
			endif
			var p = pos
			var negative = false
			if std.__from_chars_fp.load_u8( raw, p ) = std.json.__ascii.minus then
				negative = true
				p = p + 1
				if p = following then
					return false
				endif
			endif
			var int_start = p
			var d0 = std.__from_chars_fp.load_u8( raw, p ).sub_wrapped( 48u8 ) as UInt64
			if d0 > 9u64 then
				return false
			endif
			var sig = d0
			p = p + 1
			if p < following and d0 <> 0u64 then
				while p < following
					var d = std.__from_chars_fp.load_u8( raw, p ).sub_wrapped( 48u8 ) as UInt64
					if d > 9u64 then
						break
					endif
					sig = sig.mul_wrapped( 10u64 ).add_wrapped( d )
					p = p + 1
				wend
			endif
			var exp_adj = 0
			if p < following then
				if std.__from_chars_fp.load_u8( raw, p ) <> std.json.__ascii.dot then
					return false
				endif
				p = p + 1
				var frac_len = following - p
				' The digits that count, which must fit in sig.  d0 = 0 is then all
				' that is before the dot
				var digits = following - int_start - 1
				if d0 = 0u64 then
					digits = frac_len
				endif
				if frac_len < 1 or digits > 19 or following < 24 then
					return false
				endif
				readonly var zeros = &H3030303030303030u64
				var high = std.__from_chars_fp.load_u64( raw, following - 16 )
				var low = std.__from_chars_fp.load_u64( raw, following - 8 )
				if frac_len <= 8 then
					var before = ( 1u64 << ( 8 * ( 8 - frac_len ) ) ) - 1u64
					low = ( low & ( !before ) ) | ( zeros & before )
					high = zeros
				elseif frac_len < 16 then
					var before = ( 1u64 << ( 8 * ( 16 - frac_len ) ) ) - 1u64
					high = ( high & ( !before ) ) | ( zeros & before )
				endif
				' The 1 to 3 digits before the last 16
				var top = 0u64
				if frac_len > 16 then
					var before = ( 1u64 << ( 8 * ( 24 - frac_len ) ) ) - 1u64
					var word = ( std.__from_chars_fp.load_u64( raw, following - 24 ) & ( !before ) ) | ( zeros & before )
					var values = word.sub_wrapped( zeros )
					if ( ( word.add_wrapped( &H4646464646464646u64 ) | values ) & &H8080808080808080u64 ) <> 0u64 then
						return false
					endif
					top = std.numeric.__ParseEightDigitValues( values )
				endif
				var high_values = high.sub_wrapped( zeros )
				var low_values = low.sub_wrapped( zeros )
				var wrong = high.add_wrapped( &H4646464646464646u64 ) | high_values | low.add_wrapped( &H4646464646464646u64 ) | low_values
				if ( wrong & &H8080808080808080u64 ) <> 0u64 then
					return false
				endif
				var frac_val = std.numeric.__ParseEightDigitValues( high_values ) * 100000000u64 + std.numeric.__ParseEightDigitValues( low_values )
				frac_val = frac_val.add_wrapped( top.mul_wrapped( 10000000000000000u64 ) )
				sig = sig.mul_wrapped( __pow10_u64[frac_len] ).add_wrapped( frac_val )
				exp_adj = -frac_len
			else
				if following - int_start > 19 then
					return false
				endif
			endif
			if sig = 0u64 then
				when T is Float64 then
					result = std.bit_cast( Float64, std.__from_chars_fp.pack_bits( negative, 0u64, 0, 52, 63 ) ) as T
				else
					result = std.bit_cast( Float32, UInt32.from_wrapped( std.__from_chars_fp.pack_bits( negative, 0u64, 0, 23, 31 ) ) ) as T
				endwhen
				return true
			endif
			when T is Float64 then
				if sig < ( 1u64 << 53 ) then
					var f = sig as Float64
					if exp_adj < 0 then
						f = f / std.__from_chars_fp.pow10_f64[-exp_adj]
					endif
					if negative then
						f = -f
					endif
					result = f as T
					return true
				endif
				result = std.bit_cast( Float64, std.optimization.inline( std.__from_chars_fp.eisellemire( Float64, negative, exp_adj, sig ) ) ) as T
			else
				if sig < ( 1u64 << 24 ) and exp_adj >= -10 then
					var f = sig as Float32
					if exp_adj < 0 then
						f = f / std.__from_chars_fp.pow10_f32[-exp_adj]
					endif
					if negative then
						f = -f
					endif
					result = f as T
					return true
				endif
				result = std.bit_cast( Float32, UInt32.from_wrapped( std.optimization.inline( std.__from_chars_fp.eisellemire( Float32, negative, exp_adj, sig ) ) ) ) as T
			endwhen
			return true
		endfunction

		function read_integer_text( work )
			values.seek( at )
			var result = values.read_integer_text( work )
			end_scalar( )
			return result
		endfunction

		' The text of a string, as Reader.read_text lends it
		unsafe function read_text( work )
			var text = Byte[0]
			var first = 0
			var count = 0
			if not __plain_string( first, count ) then
				values.seek( at )
				values.__read_text_parts( text, first, count )
				' What follows a string is the next token, whatever it is
				at = std.optimization.inline( index.__advance_unchecked( 1 ) )
				if text.is_empty( ) then
					check_utf8_range( first, count )
				else
					if std.optimization.unlikely( not __IsValidUtf8( text.view( 0, text.size( ) ) ) ) then
						refuse_utf8_range( first, count )
					endif
				endif
			endif
			var bytes = input.view( first, count )
			if not text.is_empty( ) then
				bytes = text.view( 0, text.size( ) )
			endif
			return work( bytes )
		endfunction

		' When reading is at a string with no escapes, moves past it and says
		' where its bytes are in the input
		private unsafe function __plain_string( start as Int64 mutable, length as Int64 mutable ) as Boolean
			var size = input.size( )
			if at < size and ( input[at] as UInt8 ) = std.json.__ascii.quote then
				var first = at + 1
				var pos = first
				var non_ascii = 0u64
				var found = false
				while pos + 32 <= size
					readonly var block = std.simd.UInt8x32( input, pos )
					readonly var special = std.simd.bits( ( block < std.simd.UInt8x32( 32u8 ) ) or ( block = std.simd.UInt8x32( 34u8 ) ) or ( block = std.simd.UInt8x32( 92u8 ) ) )
					readonly var high = std.simd.bits( block > std.simd.UInt8x32( 127u8 ) )
					if special <> 0u64 then
						var off = special.count_trailing_zeros( ) as Int64
						non_ascii = non_ascii | ( high & ( ( 1u64 << off ) - 1u64 ) )
						pos = pos + off
						found = true
						break
					endif
					non_ascii = non_ascii | high
					pos = pos + 32
				wend
				if not found then
					while pos < size
						var unit = input[pos] as UInt8
						if unit < 32u8 or unit = 34u8 or unit = 92u8 then
							break
						endif
						non_ascii = non_ascii | ( ( unit & 128u8 ) as UInt64 )
						pos = pos + 1
					wend
				endif
				if pos < size and ( input[pos] as UInt8 ) = std.json.__ascii.quote then
					var count = pos - first
					if std.optimization.unlikely( non_ascii <> 0u64 ) then
						check_utf8_range( first, count )
					endif
					start = first
					length = count
					at = std.optimization.inline( index.__advance_unchecked( 1 ) )
					return true
				endif
			endif
			return false
		endfunction

		private function check_utf8_range( start as Int64, count as Int64 )
			if std.optimization.unlikely( not __IsValidUtf8( input.view( start, count ) ) ) then
				refuse_utf8_range( start, count )
			endif
		endfunction

		private cold function refuse_utf8_range( start as Int64, count as Int64 )
			var pos = start
			var stop = start + count
			while pos < stop
				var lead = input[pos] as UInt8
				var length = 1
				if lead >= 240u8 then
					length = 4
				elseif lead >= 224u8 then
					length = 3
				elseif lead >= 192u8 then
					length = 2
				endif
				if pos + length > stop or not __IsValidUtf8( input.view( pos, length ) ) then
					break
				endif
				pos = pos + length
			wend
			throw std.json.ParseError( std.json.ParseReason.invalid_string, pos, "The text is not valid UTF-8" )
		endfunction

		private cold function __read_string_slow( ) as String
			var start = at
			values.seek( at )
			var text = Byte[0]
			var first = 0
			var count = 0
			values.__read_text_parts( text, first, count )
			if text.is_empty( ) then
				check_utf8_range( first, count )
				var result = ""
				result.__SetValidView( input.view( first, count ) )
				at = index.advance( 1 )
				return result
			endif
			if std.optimization.unlikely( not __IsValidUtf8( text.view( 0, text.size( ) ) ) ) then
				refuse_utf8_range( start + 1, values.__at( ) - start - 2 )
			endif
			var result = String( text, std.optimization.promise_valid_data )
			' What follows a string is the next token, whatever it is
			at = index.advance( 1 )
			return result
		endfunction

		unsafe function read_string( ) as String
			var raw = input.__Data( )
			var size = input.size( )
			if std.optimization.likely( at < size and std.__from_chars_fp.load_u8( raw, at ) = std.json.__ascii.quote ) then
				var start = at + 1
				var pos = start
				var non_ascii = 0u64
				var found = false
				while pos + 32 <= size
					readonly var block = std.simd.UInt8x32( input, pos )
					readonly var special = std.simd.bits( ( block < std.simd.UInt8x32( 32u8 ) ) or ( block = std.simd.UInt8x32( 34u8 ) ) or ( block = std.simd.UInt8x32( 92u8 ) ) )
					readonly var high = std.simd.bits( block > std.simd.UInt8x32( 127u8 ) )
					if special <> 0u64 then
						var off = special.count_trailing_zeros( ) as Int64
						non_ascii = non_ascii | ( high & ( ( 1u64 << off ) - 1u64 ) )
						pos = pos + off
						found = true
						break
					endif
					non_ascii = non_ascii | high
					pos = pos + 32
				wend
				if not found then
					while pos < size
						var unit = std.__from_chars_fp.load_u8( raw, pos )
						if unit < 32u8 or unit = 34u8 or unit = 92u8 then
							break
						endif
						non_ascii = non_ascii | ( ( unit & 128u8 ) as UInt64 )
						pos = pos + 1
					wend
				endif
				if std.optimization.likely( pos < size ) then
					var stop_unit = std.__from_chars_fp.load_u8( raw, pos )
					if std.optimization.likely( stop_unit = std.json.__ascii.quote ) then
						var count = pos - start
						var result = ""
						if count > 0 then
							if non_ascii = 0u64 then
								var dest = result.__FillAscii( count )
								std.copy_to_handle( std.sys.view( Byte, std.sys.offset( raw, start ), count ), dest )
							else
								check_utf8_range( start, count )
								result.__SetValidNonAsciiView( input.view( start, count ) )
							endif
						endif
						at = std.optimization.inline( index.__advance_unchecked( 1 ) )
						return result
					endif
					if stop_unit = 92u8 then
						' The closing quote is the last thing before the next token
						var end = std.optimization.inline( index.__peek_unchecked( 1 ) )
						if end > pos and end <= size then
							while end > pos and std.json.__is_space( std.__from_chars_fp.load_u8( raw, end - 1 ) )
								end = end - 1
							wend
							end = end - 1
							if end > pos and std.__from_chars_fp.load_u8( raw, end ) = std.json.__ascii.quote then
								values.seek( at )
								var result = values.__read_escaped_string( end )
								at = std.optimization.inline( index.__advance_unchecked( 1 ) )
								return result
							endif
						endif
					endif
				endif
			endif
			return __read_string_slow( )
		endfunction

		function begin_array( )
			begin( std.json.__ascii.open_bracket )
		endfunction

		function has_element( ) as Boolean
			return std.optimization.inline( has_more( std.json.__ascii.close_bracket ) )
		endfunction

		' As has_element, keeping the answer for __has_next, which takes nothing.
		' It is for one array at a time, whose elements can have arrays in them
		function __next_element( )
			another = has_element( )
		endfunction

		function __has_next( ) as Boolean
			return another
		endfunction

		function begin_object( )
			begin( std.json.__ascii.open_brace )
		endfunction

		function has_member( ) as Boolean
			return std.optimization.inline( has_more( std.json.__ascii.close_brace ) )
		endfunction

		function read_key( ) as String
			if current( ) <> std.json.__ascii.quote then
				throw error( std.json.ParseReason.unexpected_token, "Expected a string" )
			endif
			var key = read_string( )
			colon( )
			return key
		endfunction

		function match_key( readonly name as String ) as Boolean
			if not std.json.__is_plain_key( name ) then
				return false
			endif
			return __match_plain_key( name )
		endfunction

		' Tries to consume the next member of the open object in one step when
		' its key is name (known plain) with only space between its closing quote
		' and the : handles , (when not first) + "name" + : and leaves at on the
		' value.
		' Returns false without changing reader state if anything differs
		unsafe function __step_plain_member( readonly name as String, name_len as Int64, ensured as Boolean = false ) as Boolean
			if not ensured then
				index.ensure( input )
			endif
			var raw = input.__Data( )
			var size = input.size( )
			if std.optimization.unlikely( at >= size ) then
				return false
			endif
			var skip = 0
			var key_at = at
			if not opened then
				if std.__from_chars_fp.load_u8( raw, at ) <> std.json.__ascii.comma then
					return false
				endif
				skip = 1
				key_at = std.optimization.inline( index.__peek_unchecked( 1 ) )
			endif
			var colon_at = std.optimization.inline( index.__peek_unchecked( skip + 1 ) )
			if colon_at >= size then
				return false
			endif
			var quote_at = key_at + name_len + 1
			if colon_at <= quote_at then
				return false
			endif
			if std.__from_chars_fp.load_u8( raw, colon_at ) <> std.json.__ascii.colon or std.__from_chars_fp.load_u8( raw, key_at ) <> std.json.__ascii.quote or std.__from_chars_fp.load_u8( raw, quote_at ) <> std.json.__ascii.quote then
				return false
			endif
			if not std.optimization.inline( name.__IsText( std.sys.offset( raw, key_at + 1 ), name_len ) ) then
				return false
			endif
			if std.optimization.unlikely( colon_at <> quote_at + 1 ) then
				if not __is_space_until( quote_at + 1, colon_at ) then
					return false
				endif
			endif
			opened = false
			at = std.optimization.inline( index.__advance_unchecked( skip + 2 ) )
			return true
		endfunction

		' The name and the colon are the next two entries, and the colon says
		' where the name ends, so nothing is searched for
		unsafe function __match_plain_key( readonly name as String ) as Boolean
			var size = std.as_bytes( name ).size( )
			var after = index.peek( 1 )
			if after >= input.size( ) then
				return false
			endif
			var quote_at = at + size + 1
			if after <= quote_at then
				return false
			endif
			if ( input[after] as UInt8 ) <> std.json.__ascii.colon or ( input[at] as UInt8 ) <> std.json.__ascii.quote or ( input[quote_at] as UInt8 ) <> std.json.__ascii.quote then
				return false
			endif
			if not std.optimization.inline( name.__IsText( input.view( at + 1, size ).__Data( ), size ) ) then
				return false
			endif
			if std.optimization.unlikely( after <> quote_at + 1 ) then
				if not __is_space_until( quote_at + 1, after ) then
					return false
				endif
			endif
			at = index.advance( 2 )
			return true
		endfunction

		' Whether the next two entries are a quoted key immediately followed by
		' :.  Sets key_start and key_size to the raw bytes between the quotes
		unsafe function __peek_raw_key( key_start as Int64 mutable, key_size as Int64 mutable ) as Boolean
			var raw = input.__Data( )
			var size = input.size( )
			var after = std.optimization.inline( index.__peek_unchecked( 1 ) )
			if std.optimization.unlikely( at >= size or after >= size or after < at + 2 ) then
				return false
			endif
			if std.optimization.unlikely( std.__from_chars_fp.load_u8( raw, after ) <> std.json.__ascii.colon or std.__from_chars_fp.load_u8( raw, at ) <> std.json.__ascii.quote ) then
				return false
			endif
			' The closing quote is before the colon, with at most space between
			var last = after - 1
			if std.optimization.unlikely( std.__from_chars_fp.load_u8( raw, last ) <> std.json.__ascii.quote ) then
				while last > at and std.json.__is_space( std.__from_chars_fp.load_u8( raw, last ) )
					last = last - 1
				wend
				if last = at or std.__from_chars_fp.load_u8( raw, last ) <> std.json.__ascii.quote then
					return false
				endif
			endif
			key_start = at + 1
			key_size = last - at - 1
			return true
		endfunction

		' Whether the bytes from start up to stop are all space.  stop is no more
		' than the size
		private function __is_space_until( start as Int64, stop as Int64 ) as Boolean
			var pos = start
			while pos < stop
				if not std.json.__is_space( input[pos] as UInt8 ) then
					return false
				endif
				pos = pos + 1
			wend
			return true
		endfunction

		' First byte of a non-empty raw key
		unsafe function __key_byte( start as Int64 ) as UInt8
			return std.__from_chars_fp.load_u8( input.__Data( ), start )
		endfunction

		' Whether the raw key bytes at [start, start + size) equal name
		unsafe function __raw_key_is( key_start as Int64, key_size as Int64, readonly name as String ) as Boolean
			return std.optimization.inline( name.__IsText( std.sys.offset( input.__Data( ), key_start ), key_size ) )
		endfunction

		' Advances past a raw key and its :
		unsafe function __consume_raw_key( )
			at = std.optimization.inline( index.__advance_unchecked( 2 ) )
		endfunction

		' Whether the raw key bytes at [start, start + size) are plain ASCII
		' (no quotes, backslashes, control characters, or non-ASCII bytes)
		function __is_plain_ascii_key( start as Int64, size as Int64 ) as Boolean
			var pos = start
			var stop = start + size
			while pos + 16 <= stop
				readonly var block = std.simd.UInt8x16( input, pos )
				if std.simd.any( ( block < std.simd.UInt8x16( 32u8 ) ) or ( block > std.simd.UInt8x16( 127u8 ) ) or ( block = std.simd.UInt8x16( 34u8 ) ) or ( block = std.simd.UInt8x16( 92u8 ) ) ) then
					return false
				endif
				pos = pos + 16
			wend
			while pos < stop
				var unit = input[pos] as UInt8
				if unit < 32u8 or unit > 127u8 or unit = 34u8 or unit = 92u8 then
					return false
				endif
				pos = pos + 1
			wend
			return true
		endfunction

		' Where the next value starts, to go back to with seek
		function position( ) as Int64
			return at
		endfunction

		function seek( position as Int64 )
			at = index.seek( input, position )
		endfunction

		function __token_position( ) as Int64
			return index.token_position( )
		endfunction

		unsafe function __seek_hint( position as Int64, hint as Int64 )
			at = index.seek_hint( input, position, hint )
		endfunction

		' 1 = scalar start (" - 0..9 t f n), 0 = anything else
		const __is_scalar_start = {
			0u8, 0u8, 0u8, 0u8, 0u8, 0u8, 0u8, 0u8, 0u8, 0u8, 0u8, 0u8, 0u8, 0u8, 0u8, 0u8,
			0u8, 0u8, 0u8, 0u8, 0u8, 0u8, 0u8, 0u8, 0u8, 0u8, 0u8, 0u8, 0u8, 0u8, 0u8, 0u8,
			0u8, 0u8, 1u8, 0u8, 0u8, 0u8, 0u8, 0u8, 0u8, 0u8, 0u8, 0u8, 0u8, 1u8, 0u8, 0u8,
			1u8, 1u8, 1u8, 1u8, 1u8, 1u8, 1u8, 1u8, 1u8, 1u8, 0u8, 0u8, 0u8, 0u8, 0u8, 0u8,
			0u8, 0u8, 0u8, 0u8, 0u8, 0u8, 0u8, 0u8, 0u8, 0u8, 0u8, 0u8, 0u8, 0u8, 0u8, 0u8,
			0u8, 0u8, 0u8, 0u8, 0u8, 0u8, 0u8, 0u8, 0u8, 0u8, 0u8, 0u8, 0u8, 0u8, 0u8, 0u8,
			0u8, 0u8, 0u8, 0u8, 0u8, 0u8, 1u8, 0u8, 0u8, 0u8, 0u8, 0u8, 0u8, 0u8, 1u8, 0u8,
			0u8, 0u8, 0u8, 0u8, 1u8, 0u8, 0u8, 0u8, 0u8, 0u8, 0u8, 0u8, 0u8, 0u8, 0u8, 0u8,
			0u8, 0u8, 0u8, 0u8, 0u8, 0u8, 0u8, 0u8, 0u8, 0u8, 0u8, 0u8, 0u8, 0u8, 0u8, 0u8,
			0u8, 0u8, 0u8, 0u8, 0u8, 0u8, 0u8, 0u8, 0u8, 0u8, 0u8, 0u8, 0u8, 0u8, 0u8, 0u8,
			0u8, 0u8, 0u8, 0u8, 0u8, 0u8, 0u8, 0u8, 0u8, 0u8, 0u8, 0u8, 0u8, 0u8, 0u8, 0u8,
			0u8, 0u8, 0u8, 0u8, 0u8, 0u8, 0u8, 0u8, 0u8, 0u8, 0u8, 0u8, 0u8, 0u8, 0u8, 0u8,
			0u8, 0u8, 0u8, 0u8, 0u8, 0u8, 0u8, 0u8, 0u8, 0u8, 0u8, 0u8, 0u8, 0u8, 0u8, 0u8,
			0u8, 0u8, 0u8, 0u8, 0u8, 0u8, 0u8, 0u8, 0u8, 0u8, 0u8, 0u8, 0u8, 0u8, 0u8, 0u8,
			0u8, 0u8, 0u8, 0u8, 0u8, 0u8, 0u8, 0u8, 0u8, 0u8, 0u8, 0u8, 0u8, 0u8, 0u8, 0u8,
			0u8, 0u8, 0u8, 0u8, 0u8, 0u8, 0u8, 0u8, 0u8, 0u8, 0u8, 0u8, 0u8, 0u8, 0u8, 0u8
		} as UInt8[const 256]

		' Passes over the next value.
		' A string, number, true, false or null: only its first byte is checked,
		' so 01, nul, a bad escape or a raw control character in a string pass.
		' An array or object: passed over to its matching close, counting { and
		' [ alike.  Nothing inside is checked: not commas, colons, keys, values
		' or which kind of bracket closes which.  There is no depth limit.
		' It is an error when a value cannot start with that byte, or the text
		' ends first.  UTF-8 is not checked either
		unsafe function skip( )
			index.ensure( input )
			var raw = input.__Data( )
			var size = input.size( )
			if std.optimization.unlikely( at >= size ) then
				throw error( std.json.ParseReason.unexpected_end, "The text ends early" )
			endif
			var unit = std.__from_chars_fp.load_u8( raw, at )
			if unit <> std.json.__ascii.open_bracket and unit <> std.json.__ascii.open_brace then
				if __is_scalar_start[unit as Int64] <> 0u8 then
					at = index.advance( 1 )
					if at >= size and index.is_in_string( ) then
						throw error( std.json.ParseReason.unexpected_end, "The text ends early" )
					endif
					return
				endif
				throw error( std.json.ParseReason.unexpected_token, "Expected a value" )
			endif
			var win = index.__window_data( )
			var cur = index.__current( ) + 1
			var count = index.__count( )
			var open = 1
			while open > 0
				if std.optimization.unlikely( cur >= count ) then
					index.__set_current( cur )
					index.ensure( input )
					cur = index.__current( )
					count = index.__count( )
					if std.optimization.unlikely( cur >= count ) then
						at = size
						throw error( std.json.ParseReason.unexpected_end, "The text ends early" )
					endif
				endif
				' 0 for { and [, 2 for } and ], 1 for \ or | (adds 0), > 2 otherwise
				var pos = std.__from_chars_fp.load_u32( win, cur * 4 ) as Int64
				var bracket = ( std.__from_chars_fp.load_u8( raw, pos ) & &HDFu8 ).sub_wrapped( &H5Bu8 )
				cur = cur + 1
				while bracket > 2u8 and cur < count
					pos = std.__from_chars_fp.load_u32( win, cur * 4 ) as Int64
					bracket = ( std.__from_chars_fp.load_u8( raw, pos ) & &HDFu8 ).sub_wrapped( &H5Bu8 )
					cur = cur + 1
				wend
				if bracket <= 2u8 then
					open = open + 1 - ( bracket as Int64 )
				endif
			wend
			index.__set_current( cur )
			index.ensure( input )
			at = index.peek( 0 )
		endfunction

		' Skips the rest of an open object up to and including its closing }.
		' Used by non-strict classes once all declared members have been read.
		' A , or } must be next.  After it only brackets are counted, as in skip,
		' so a trailing comma or a repeated key is accepted, but the bracket that
		' closes the object must be }
		unsafe function __skip_object_tail( )
			index.ensure( input )
			var raw = input.__Data( )
			var size = input.size( )
			if std.optimization.unlikely( at >= size ) then
				throw error( std.json.ParseReason.unexpected_end, "The text ends early" )
			endif
			var unit = std.__from_chars_fp.load_u8( raw, at )
			var first = opened
			opened = false
			if unit = std.json.__ascii.close_brace then
				at = index.advance( 1 )
				depth = depth - 1
				return
			endif
			var win = index.__window_data( )
			var cur = index.__current( )
			if not first then
				if std.optimization.unlikely( unit <> std.json.__ascii.comma ) then
					throw error( std.json.ParseReason.unexpected_token, "Expected , or }" )
				endif
				cur = cur + 1
			endif
			var count = index.__count( )
			var open = 1
			var last_pos = at
			while open > 0
				if std.optimization.unlikely( cur >= count ) then
					index.__set_current( cur )
					index.ensure( input )
					cur = index.__current( )
					count = index.__count( )
					if std.optimization.unlikely( cur >= count ) then
						at = size
						throw error( std.json.ParseReason.unexpected_end, "The text ends early" )
					endif
				endif
				last_pos = std.__from_chars_fp.load_u32( win, cur * 4 ) as Int64
				var bracket = ( std.__from_chars_fp.load_u8( raw, last_pos ) & &HDFu8 ).sub_wrapped( &H5Bu8 )
				cur = cur + 1
				while bracket > 2u8 and cur < count
					last_pos = std.__from_chars_fp.load_u32( win, cur * 4 ) as Int64
					bracket = ( std.__from_chars_fp.load_u8( raw, last_pos ) & &HDFu8 ).sub_wrapped( &H5Bu8 )
					cur = cur + 1
				wend
				if bracket <= 2u8 then
					open = open + 1 - ( bracket as Int64 )
				endif
			wend
			if std.optimization.unlikely( std.__from_chars_fp.load_u8( raw, last_pos ) <> std.json.__ascii.close_brace ) then
				at = last_pos
				throw error( std.json.ParseReason.unexpected_token, "Expected , or }" )
			endif
			index.__set_current( cur )
			index.ensure( input )
			at = index.peek( 0 )
			depth = depth - 1
		endfunction

		' Checks that nothing but space follows
		function finish( )
			if at < input.size( ) then
				throw error( std.json.ParseReason.unexpected_token, "Expected the end of the text" )
			endif
		endfunction

		' A ParseError at where reading has got to
		function error( reason as std.json.ParseReason, message as String ) as std.json.ParseError
			return std.json.ParseError( reason, at, message )
		endfunction

		private cold function throw_unexpected_end( )
			throw error( std.json.ParseReason.unexpected_end, "The text ends early" )
		endfunction

		private cold function throw_expected_begin( bracket as UInt8 )
			if bracket = std.json.__ascii.open_brace then
				throw error( std.json.ParseReason.unexpected_token, "Expected an object" )
			endif
			throw error( std.json.ParseReason.unexpected_token, "Expected an array" )
		endfunction

		private cold function throw_expected_more( bracket as UInt8 )
			if bracket = std.json.__ascii.close_brace then
				throw error( std.json.ParseReason.unexpected_token, "Expected , or }" )
			endif
			throw error( std.json.ParseReason.unexpected_token, "Expected , or ]" )
		endfunction

		private cold function throw_too_deep( )
			throw error( std.json.ParseReason.too_deep, "Arrays and objects are too deep" )
		endfunction

		' The byte of the token that reading is at, which there has to be
		private unsafe function current( ) as UInt8
			if std.optimization.unlikely( at >= input.size( ) ) then
				throw_unexpected_end( )
			endif
			return std.__from_chars_fp.load_u8( input.__Data( ), at )
		endfunction

		' Goes on from a number or literal, which has to end at space or at the
		' token after it
		private function end_scalar( )
			var end = values.__at( )
			at = index.advance( 1 )
			check_end( end, at )
		endfunction

		' end is where a number or literal ended, and following the token after it
		private function check_end( end as Int64, following as Int64 )
			if end <> following then
				var unit = input[end] as UInt8
				if unit <> std.json.__ascii.space and unit <> std.json.__ascii.line_feed and unit <> std.json.__ascii.carriage_return and unit <> std.json.__ascii.tab then
					throw std.json.ParseError( std.json.ParseReason.unexpected_token, end, "Expected the end of the value" )
				endif
			endif
		endfunction

		private function colon( )
			if current( ) <> std.json.__ascii.colon then
				throw error( std.json.ParseReason.unexpected_token, "Expected :" )
			endif
			at = index.advance( 1 )
		endfunction

		private unsafe function begin( bracket as UInt8 )
			if std.optimization.unlikely( current( ) <> bracket ) then
				throw_expected_begin( bracket )
			endif
			if std.optimization.unlikely( depth = max_depth ) then
				throw_too_deep( )
			endif
			depth = depth + 1
			opened = true
			at = std.optimization.inline( index.__advance_unchecked( 1 ) )
		endfunction

		private unsafe function has_more( bracket as UInt8 ) as Boolean
			index.ensure( input )
			var unit = current( )
			var first = opened
			opened = false
			if unit = bracket then
				at = std.optimization.inline( index.__advance_unchecked( 1 ) )
				depth = depth - 1
				return false
			endif
			if not first then
				if std.optimization.unlikely( unit <> std.json.__ascii.comma ) then
					throw_expected_more( bracket )
				endif
				at = std.optimization.inline( index.__advance_unchecked( 1 ) )
			endif
			return true
		endfunction
	endclass
endnamespace

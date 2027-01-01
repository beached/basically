' PROVIDES: std.json.SimdReader
' Reads JSON from token to token of an index, as JSON Link's from_json_simd
' does.  The grammar is checked on the entries, so space is never looked at, and
' each value ends where the entry after it says.  A Reader converts the value
' that reading is at
namespace std.json
	' What skipping expects of the next token
	enum __Expects
		value
		first_value
		name
		first_name
		comma_or_close
	endenum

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

		function SimdReader( bytes as View( of Byte[] ) )
			input = bytes
			values = std.json.Reader( bytes )
			at = index.seek( input, 0 )
		endfunction

		function kind( ) as std.json.Kind
			values.seek( at )
			return values.kind( )
		endfunction

		function read_null( )
			values.seek( at )
			values.read_null( )
			end_scalar( )
		endfunction

		function read_boolean( ) as Boolean
			values.seek( at )
			var result = values.read_boolean( )
			end_scalar( )
			return result
		endfunction

		function read_number( T as Type const ) as T
			when T is Int64 or T is UInt64 then
				var bounded as T
				if __bounded_integer( bounded ) then
					return bounded
				endif
			endwhen
			values.seek( at )
			var result = values.read_number( T )
			end_scalar( )
			return result
		endfunction

		' Reads a whole array of a few numbers when the entries show it is one:
		' [, then each number with a , or the ] after it.  Gives false, having
		' read nothing, when they show anything else, for the caller to read it
		' element by element and report what is wrong
		function __read_numbers( of A )( result as A mutable ) as Boolean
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
			for n = 0 to count
				values.seek( index.peek( 2 * n + 1 ) )
				result[n] = values.read_number( E )
				check_end( values.__at( ), index.peek( 2 * n + 2 ) )
			next
			at = index.advance( 2 * count + 1 )
			return true
		endfunction

		' An integer of up to 16 digits with the next entry right after it, as
		' in JSON Link's from_json_simd.  The entry says where it ends, so the 16
		' bytes that end there are converted at once, with those before the number
		' taken as zeros.  Gives false, having read nothing, for anything else,
		' which values then reads or reports
		private unsafe function __bounded_integer( of T )( result as T mutable ) as Boolean
			var following = index.peek( 1 )
			if at >= input.size( ) or following < 16 then
				return false
			endif
			var first = at
			var negative = false
			when T is Int64 then
				if ( input[at] as UInt8 ) = std.json.__ascii.minus then
					negative = true
					first = at + 1
				endif
			endwhen
			var digits = following - first
			if digits < 1 or digits > 16 or ( digits > 1 and ( input[first] as UInt8 ) = std.json.__ascii.digit_0 ) then
				return false
			endif
			readonly var zeros = &H3030303030303030u64
			var high = std.__from_chars_fp.load_u64( input.__Data( ), following - 16 )
			var low = std.__from_chars_fp.load_u64( input.__Data( ), following - 8 )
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
			when T is Int64 then
				result = value as Int64
				if negative then
					result = -result
				endif
			else
				result = value
			endwhen
			at = index.advance( 1 )
			return true
		endfunction

		function read_integer_text( work )
			values.seek( at )
			var result = values.read_integer_text( work )
			end_scalar( )
			return result
		endfunction

		function read_string( ) as String
			values.seek( at )
			var result = values.read_string( )
			' What follows a string is the next token, whatever it is
			at = index.advance( 1 )
			return result
		endfunction

		function begin_array( )
			begin( std.json.__ascii.open_bracket, "Expected an array" )
		endfunction

		function has_element( ) as Boolean
			return has_more( std.json.__ascii.close_bracket, "Expected , or ]" )
		endfunction

		function begin_object( )
			begin( std.json.__ascii.open_brace, "Expected an object" )
		endfunction

		function has_member( ) as Boolean
			return has_more( std.json.__ascii.close_brace, "Expected , or }" )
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

		' The name and the colon are the next two entries, and the colon says
		' where the name ends, so nothing is searched for.  A name with space
		' before its colon is left to read_key
		unsafe function __match_plain_key( readonly name as String ) as Boolean
			var size = std.as_bytes( name ).size( )
			var after = index.peek( 1 )
			if after - at <> size + 2 or after >= input.size( ) then
				return false
			endif
			if ( input[after] as UInt8 ) <> std.json.__ascii.colon or ( input[at] as UInt8 ) <> std.json.__ascii.quote or ( input[after - 1] as UInt8 ) <> std.json.__ascii.quote then
				return false
			endif
			if not name.__IsText( input.view( at + 1, size ).__Data( ), size ) then
				return false
			endif
			at = index.advance( 2 )
			return true
		endfunction

		' Where the next value starts, to go back to with seek
		function position( ) as Int64
			return at
		endfunction

		function seek( position as Int64 )
			at = index.seek( input, position )
		endfunction

		' Passes over the next value.  The brackets, commas, colons and names are
		' checked, and of each other value only its first byte
		function skip( )
			' A bit for each array and object that is open, set for an object
			var objects as UInt64[const 8]
			var open = 0
			var in_object = false
			var expects = std.json.__Expects.value
			var unit = current( )
			while true
				index.ensure( input )
				var is_close = unit = std.json.__ascii.close_bracket or unit = std.json.__ascii.close_brace
				var closes = is_close and in_object = ( unit = std.json.__ascii.close_brace )
				var completed = false
				switch expects
					case std.json.__Expects.name, std.json.__Expects.first_name
						if closes and expects = std.json.__Expects.first_name then
							open = open - 1
							completed = true
						else
							if unit <> std.json.__ascii.quote then
								throw error( std.json.ParseReason.unexpected_token, "Expected a string" )
							endif
							at = index.advance( 1 )
							if current( ) <> std.json.__ascii.colon then
								throw error( std.json.ParseReason.unexpected_token, "Expected :" )
							endif
							expects = std.json.__Expects.value
						endif
					case std.json.__Expects.value, std.json.__Expects.first_value
						if closes and expects = std.json.__Expects.first_value then
							open = open - 1
							completed = true
						elseif unit = std.json.__ascii.open_bracket or unit = std.json.__ascii.open_brace then
							if depth + open = max_depth then
								throw error( std.json.ParseReason.too_deep, "Arrays and objects are too deep" )
							endif
							in_object = unit = std.json.__ascii.open_brace
							var bit = 1u64 << ( open % 64 )
							if in_object then
								objects[open / 64] = objects[open / 64] | bit
								expects = std.json.__Expects.first_name
							else
								objects[open / 64] = objects[open / 64] & ( !bit )
								expects = std.json.__Expects.first_value
							endif
							open = open + 1
						elseif unit = std.json.__ascii.quote or unit = std.json.__ascii.minus or ( unit >= std.json.__ascii.digit_0 and unit <= std.json.__ascii.digit_9 ) or unit = std.json.__ascii.lower_t or unit = std.json.__ascii.lower_f or unit = std.json.__ascii.lower_n then
							completed = true
						else
							throw error( std.json.ParseReason.unexpected_token, "Expected a value" )
						endif
					case std.json.__Expects.comma_or_close
						if unit = std.json.__ascii.comma then
							if in_object then
								expects = std.json.__Expects.name
							else
								expects = std.json.__Expects.value
							endif
						elseif closes then
							open = open - 1
							completed = true
						else
							throw error( std.json.ParseReason.unexpected_token, "Expected , or the end" )
						endif
				endswitch
				at = index.advance( 1 )
				if completed then
					if open = 0 then
						' Only a string that the text ends in has nothing after it
						if at >= input.size( ) and index.is_in_string( ) then
							throw error( std.json.ParseReason.unexpected_end, "The text ends early" )
						endif
						return
					endif
					in_object = ( ( objects[( open - 1 ) / 64] >> ( ( open - 1 ) % 64 ) ) & 1u64 ) <> 0u64
					expects = std.json.__Expects.comma_or_close
				endif
				unit = current( )
			wend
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

		' The byte of the token that reading is at, which there has to be
		private function current( ) as UInt8
			if at >= input.size( ) then
				throw error( std.json.ParseReason.unexpected_end, "The text ends early" )
			endif
			return input[at] as UInt8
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

		private function begin( bracket as UInt8, readonly message as String )
			if current( ) <> bracket then
				throw error( std.json.ParseReason.unexpected_token, message )
			endif
			if depth = max_depth then
				throw error( std.json.ParseReason.too_deep, "Arrays and objects are too deep" )
			endif
			depth = depth + 1
			opened = true
			at = index.advance( 1 )
		endfunction

		private function has_more( bracket as UInt8, readonly message as String ) as Boolean
			index.ensure( input )
			var unit = current( )
			var first = opened
			opened = false
			if unit = bracket then
				at = index.advance( 1 )
				depth = depth - 1
				return false
			endif
			if not first then
				if unit <> std.json.__ascii.comma then
					throw error( std.json.ParseReason.unexpected_token, message )
				endif
				at = index.advance( 1 )
			endif
			return true
		endfunction
	endclass
endnamespace

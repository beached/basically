' PROVIDES: std.json.Reader, std.json.SimdReader, std.json.BasicReader
' PROVIDES: std.json.ParseError, std.json.ParseReason
' Reading JSON from bytes that are all in memory
namespace std.json
	' Why text could not be read
	enum ParseReason
		' The text stops part way through a value
		unexpected_end
		' Something else is where a value or punctuation has to be
		unexpected_token
		' Not a number as JSON spells one, or not one of the type asked for
		invalid_number
		number_out_of_range
		' A control character, a bad escape or bytes that are not UTF-8
		invalid_string
		' A class needs a member that the object does not have
		missing_member
		' A strict class is given a key that it has no member for
		unknown_member
		' A name or number that is none of an enum's values
		unknown_enumerator
		' A fixed size array has another number of elements
		wrong_size
		' A string that is not a date or time as its type has it
		invalid_date
		' Arrays and objects are inside one another more than Reader.max_depth
		too_deep
		' No alternative of a variant is what is there
		unknown_alternative
		' A string for a Byte array that is not base64
		invalid_base64
		' A string for a bit set that is not its 0s and 1s
		invalid_bits
	endenum

	class ParseError
		var reason as std.json.ParseReason
		' The byte of the input where it was found
		var offset as Int64
		var message as String

		operator as String
			return $"{message}, at byte {offset}"
		endoperator
	endclass

	' Reads one value after another from a view of bytes, which it keeps.  Every
	' read checks what it takes, so what is accepted is JSON
	' Where the next quote, \ or control character is at or after from, which are
	' what a JSON string cannot hold as they are, or the size when there is none
	function __next_special( readonly bytes as View( of Byte[] ), from as Int64 ) as Int64
		var n = from
		' 16 at a time while there is none.  32 and " and \
		while n + 16 <= bytes.size( )
			readonly var block = std.simd.UInt8x16( bytes, n )
			if std.simd.any( ( block < std.simd.UInt8x16( 32u8 ) ) or ( block = std.simd.UInt8x16( 34u8 ) ) or ( block = std.simd.UInt8x16( 92u8 ) ) ) then
				break
			endif
			n = n + 16
		wend
		while n < bytes.size( )
			var unit = bytes[n] as UInt8
			if unit < 32u8 or unit = 34u8 or unit = 92u8 then
				return n
			endif
			n = n + 1
		wend
		return n
	endfunction

	' What skipping with an index expects of the next token
	enum __Expects
		value
		first_value
		name
		first_name
		comma_or_close
	endenum

	class BasicReader( of Index )
		private var index as Index
		private var input as View( of Byte[] )
		private var pos = 0
		' An array or object was just begun, so no , comes before what is in it
		private var opened = false
		' How many arrays and objects are open
		private var depth = 0

		' The most that can be inside one another, which keeps a class that holds
		' its own type from using up the stack
		const max_depth = 512

		function BasicReader( bytes as View( of Byte[] ) )
			input = bytes
			' All of it is checked here, at once, so that no string has to be.
			' Outside a string there is only ASCII in JSON
			if not __IsValidUtf8( bytes ) then
				refuse_utf8( )
			endif
		endfunction

		' Throws at the first code point that is not UTF-8
		private cold function refuse_utf8( )
			while pos < input.size( )
				var lead = input[pos] as UInt8
				var length = 1
				if lead >= 240u8 then
					length = 4
				elseif lead >= 224u8 then
					length = 3
				elseif lead >= 192u8 then
					length = 2
				endif
				if pos + length > input.size( ) or not __IsValidUtf8( input.view( pos, length ) ) then
					break
				endif
				pos = pos + length
			wend
			throw error( std.json.ParseReason.invalid_string, "The text is not valid UTF-8" )
		endfunction

		' The kind of the next value, which is not read
		function kind( ) as std.json.Kind
			var unit = next_unit( )
			if unit = std.json.__ascii.quote then
				return std.json.Kind.string
			elseif unit = std.json.__ascii.open_bracket then
				return std.json.Kind.array
			elseif unit = std.json.__ascii.open_brace then
				return std.json.Kind.object
			elseif unit = std.json.__ascii.lower_t or unit = std.json.__ascii.lower_f then
				return std.json.Kind.boolean
			elseif unit = std.json.__ascii.lower_n then
				return std.json.Kind.null
			elseif unit = std.json.__ascii.minus or is_digit( unit ) then
				return std.json.Kind.number
			endif
			throw error( std.json.ParseReason.unexpected_token, "Expected a value" )
		endfunction

		function read_null( )
			_ = next_unit( )
			literal( "null" )
		endfunction

		function read_boolean( ) as Boolean
			if next_unit( ) = std.json.__ascii.lower_t then
				literal( "true" )
				return true
			endif
			literal( "false" )
			return false
		endfunction

		' A number as an integer or a float type.  An integer has no fraction or
		' exponent.  It is converted as it is read, in one pass
		function read_number( T as Type const ) as T
			var unit = next_unit( )
			var start = pos
			if unit <> std.json.__ascii.minus and not is_digit( unit ) then
				throw error( std.json.ParseReason.unexpected_token, "Expected a number" )
			endif
			var piece = input.view( start, input.size( ) - start )
			var result as T
			when __is_integer( T ) then
				var parsed = std.numeric.from_chars( piece, result )
				if parsed.count = 0 then
					refuse_number( start, T )
				endif
				' from_chars takes 007, but in JSON nothing follows a leading 0
				var first = start
				if unit = std.json.__ascii.minus then
					first = start + 1
				endif
				if first + 1 < input.size( ) and ( input[first] as UInt8 ) = std.json.__ascii.digit_0 and is_digit( input[first + 1] as UInt8 ) then
					' The number is the 0, whatever follows it, which what reads
					' next then refuses
					pos = first + 1
					return 0 as T
				endif
				pos = start + parsed.count
				if pos < input.size( ) then
					var after = input[pos] as UInt8
					if after = std.json.__ascii.dot or after = std.json.__ascii.lower_e or after = std.json.__ascii.upper_e then
						throw error_at( start, std.json.ParseReason.invalid_number, "Expected an integer" )
					endif
				endif
				if not parsed.ok( ) then
					throw out_of_range( start, T )
				endif
			else
				var parsed = std.numeric.__FromJsonFloat( piece, result )
				if parsed.count = 0 then
					refuse_number( start, T )
				endif
				pos = start + parsed.count
				if not parsed.ok( ) then
					throw out_of_range( start, T )
				endif
			endwhen
			return result
		endfunction

		' Reads an integer of any size for a type that converts it itself: work is
		' given its text, which has no fraction or exponent, and this gives what
		' work does.  The text is lent, as it is a view of what is being read
		function read_integer_text( work )
			var unit = next_unit( )
			var start = pos
			if unit <> std.json.__ascii.minus and not is_digit( unit ) then
				throw error( std.json.ParseReason.unexpected_token, "Expected a number" )
			endif
			if unit = std.json.__ascii.minus then
				pos = pos + 1
			endif
			' Nothing follows a leading 0, which what reads next then refuses
			if current( ) = std.json.__ascii.digit_0 then
				pos = pos + 1
				if pos < input.size( ) and is_digit( input[pos] as UInt8 ) then
					return work( input.view( start, pos - start ) )
				endif
			else
				digits( )
			endif
			if pos < input.size( ) then
				var after = input[pos] as UInt8
				if after = std.json.__ascii.dot or after = std.json.__ascii.lower_e or after = std.json.__ascii.upper_e then
					throw error_at( start, std.json.ParseReason.invalid_number, "Expected an integer" )
				endif
			endif
			return work( input.view( start, pos - start ) )
		endfunction

		private function out_of_range( start as Int64, T as Type const ) as std.json.ParseError
			return error_at( start, std.json.ParseReason.number_out_of_range, "The number does not fit " + std.refl.typename( T ) )
		endfunction

		' Says what is wrong with the number at start, which did not convert.  It
		' goes through the spelling to find where
		private cold function refuse_number( start as Int64, T as Type const )
			pos = start
			if current( ) = std.json.__ascii.minus then
				pos = pos + 1
			endif
			digits( )
			fraction_and_exponent( )
			' It is spelled right, so it is a - for an unsigned type
			throw out_of_range( start, T )
		endfunction

		' The text of a string, with its escapes decoded
		function read_string( ) as String
			if next_unit( ) <> std.json.__ascii.quote then
				throw error( std.json.ParseReason.unexpected_token, "Expected a string" )
			endif
			pos = pos + 1
			var text = Byte[0]
			var start = pos
			while true
				pos = std.json.__next_special( input, pos )
				var unit = current( )
				if unit = std.json.__ascii.quote then
					break
				elseif unit < std.json.__ascii.space then
					throw error( std.json.ParseReason.invalid_string, "A control character has to be escaped" )
				endif
				__AppendBytes( text, input.view( start, pos - start ) )
				append_code( text, escape( ) )
				start = pos
			wend
			' What is between the quotes and escapes is whole code points, and so is
			' what an escape gives, so it is all UTF-8
			var result = ""
			if text.is_empty( ) then
				' With no escapes, it is what is in the input
				result.__SetValidView( input.view( start, pos - start ) )
			else
				__AppendBytes( text, input.view( start, pos - start ) )
				result = String( text, std.optimization.promise_valid_data )
			endif
			pos = pos + 1
			return result
		endfunction

		' The [ of an array, whose elements has_element then asks for
		function begin_array( )
			begin( std.json.__ascii.open_bracket, "Expected an array" )
		endfunction

		' Whether the array has another element, which is then to be read.  It
		' takes the , before the element, or the ] after the last
		function has_element( ) as Boolean
			return has_more( std.json.__ascii.close_bracket, "Expected , or ]" )
		endfunction

		' The { of an object, whose members has_member then asks for
		function begin_object( )
			begin( std.json.__ascii.open_brace, "Expected an object" )
		endfunction

		' Whether the object has another member, whose key and value are then to
		' be read.  It takes the , before the member, or the } after the last
		function has_member( ) as Boolean
			return has_more( std.json.__ascii.close_brace, "Expected , or }" )
		endfunction

		' The key of a member, and the : after it
		function read_key( ) as String
			var key = read_string( )
			colon( )
			return key
		endfunction

		' Takes the key and its : when the key is name, spelled with no escapes.
		' Otherwise it takes nothing, and read_key says what the key is
		function match_key( readonly name as String ) as Boolean
			if next_unit( ) <> std.json.__ascii.quote then
				return false
			endif
			var bytes = std.as_bytes( name )
			var end = pos + 1 + bytes.size( )
			if end >= input.size( ) or ( input[end] as UInt8 ) <> std.json.__ascii.quote then
				return false
			endif
			for n = 0 to bytes.size( )
				var unit = bytes[n] as UInt8
				' These can only be in a key as escapes
				if unit < std.json.__ascii.space or unit = std.json.__ascii.quote or unit = std.json.__ascii.backslash or ( input[pos + 1 + n] as UInt8 ) <> unit then
					return false
				endif
			next
			pos = end + 1
			colon( )
			return true
		endfunction

		' Where the next value starts, to go back to with seek
		function position( ) as Int64
			skip_space( )
			return pos
		endfunction

		' Goes to a place that position gave, between reading whole values
		function seek( position as Int64 )
			pos = position
		endfunction

		' Passes over the next value, of any kind, checking all of it
		function skip( )
			when Index is std.json.__NoIndex then
				skip_checked( )
			else
				skip_by_index( )
			endwhen
		endfunction

		' Goes from token to token.  The brackets, commas, colons and names are
		' checked, and of each other value only its first byte
		private function skip_by_index( )
			' A bit for each array and object that is open, set for an object
			var objects as UInt64[const 8]
			var open = 0
			var in_object = false
			var expects = std.json.__Expects.value
			var unit = next_unit( )
			while true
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
							pos = index.next_after( input, pos )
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
						elseif unit = std.json.__ascii.quote or unit = std.json.__ascii.minus or is_digit( unit ) or unit = std.json.__ascii.lower_t or unit = std.json.__ascii.lower_f or unit = std.json.__ascii.lower_n then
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
				pos = index.next_after( input, pos )
				if completed then
					if open = 0 then
						' Only a string that the text ends in has nothing after it
						if pos >= input.size( ) and index.is_in_string( ) then
							throw error( std.json.ParseReason.unexpected_end, "The text ends early" )
						endif
						return
					endif
					in_object = ( ( objects[( open - 1 ) / 64] >> ( ( open - 1 ) % 64 ) ) & 1u64 ) <> 0u64
					expects = std.json.__Expects.comma_or_close
				endif
				if pos >= input.size( ) then
					throw error( std.json.ParseReason.unexpected_end, "The text ends early" )
				endif
				unit = input[pos] as UInt8
			wend
		endfunction

		private function skip_checked( )
			' The [ or { of each array and object that skip is inside
			var open = Byte[0]
			while true
				var unit = next_unit( )
				if unit = std.json.__ascii.open_bracket then
					begin_array( )
					if has_element( ) then
						open.append( unit as Byte )
						continue
					endif
				elseif unit = std.json.__ascii.open_brace then
					begin_object( )
					if has_member( ) then
						skip_key( )
						open.append( unit as Byte )
						continue
					endif
				else
					skip_scalar( unit )
				endif
				' A value is complete, so go on to what follows it
				var more = false
				while not more and not open.is_empty( )
					if ( open[open.size( ) - 1] as UInt8 ) = std.json.__ascii.open_bracket then
						more = has_element( )
					else
						more = has_member( )
						if more then
							skip_key( )
						endif
					endif
					if not more then
						_ = open.pop( )
					endif
				wend
				if not more then
					return
				endif
			wend
		endfunction

		private function skip_key( )
			if next_unit( ) <> std.json.__ascii.quote then
				throw error( std.json.ParseReason.unexpected_token, "Expected a string" )
			endif
			skip_string( )
			colon( )
		endfunction

		private function skip_scalar( unit as UInt8 )
			if unit = std.json.__ascii.quote then
				skip_string( )
			elseif unit = std.json.__ascii.lower_t or unit = std.json.__ascii.lower_f then
				_ = read_boolean( )
			elseif unit = std.json.__ascii.lower_n then
				read_null( )
			elseif unit = std.json.__ascii.minus or is_digit( unit ) then
				' No digit follows a leading 0, which what comes next then refuses
				if unit = std.json.__ascii.minus then
					pos = pos + 1
				endif
				if current( ) = std.json.__ascii.digit_0 then
					pos = pos + 1
				else
					digits( )
				endif
				fraction_and_exponent( )
			else
				throw error( std.json.ParseReason.unexpected_token, "Expected a value" )
			endif
		endfunction

		' Checks a string as read_string does, without making its text
		private function skip_string( )
			pos = pos + 1
			while true
				pos = std.json.__next_special( input, pos )
				var unit = current( )
				if unit = std.json.__ascii.quote then
					pos = pos + 1
					return
				elseif unit < std.json.__ascii.space then
					throw error( std.json.ParseReason.invalid_string, "A control character has to be escaped" )
				endif
				_ = escape( )
			wend
		endfunction

		private function colon( )
			if next_unit( ) <> std.json.__ascii.colon then
				throw error( std.json.ParseReason.unexpected_token, "Expected :" )
			endif
			pos = pos + 1
		endfunction

		private function begin( bracket as UInt8, readonly message as String )
			if next_unit( ) <> bracket then
				throw error( std.json.ParseReason.unexpected_token, message )
			endif
			if depth = max_depth then
				throw error( std.json.ParseReason.too_deep, "Arrays and objects are too deep" )
			endif
			depth = depth + 1
			pos = pos + 1
			opened = true
		endfunction

		private function has_more( bracket as UInt8, readonly message as String ) as Boolean
			var unit = next_unit( )
			var first = opened
			opened = false
			if unit = bracket then
				pos = pos + 1
				depth = depth - 1
				return false
			endif
			if not first then
				if unit <> std.json.__ascii.comma then
					throw error( std.json.ParseReason.unexpected_token, message )
				endif
				pos = pos + 1
			endif
			return true
		endfunction

		' Checks that nothing but space follows
		function finish( )
			skip_space( )
			if pos < input.size( ) then
				throw error( std.json.ParseReason.unexpected_token, "Expected the end of the text" )
			endif
		endfunction

		' A ParseError at where reading has got to
		function error( reason as std.json.ParseReason, message as String ) as std.json.ParseError
			return error_at( pos, reason, message )
		endfunction

		private function error_at( offset as Int64, reason as std.json.ParseReason, message as String ) as std.json.ParseError
			return std.json.ParseError( reason, offset, message )
		endfunction

		private function skip_space( )
			when Index is std.json.__NoIndex then
				while pos < input.size( )
					var unit = input[pos] as UInt8
					if unit <> std.json.__ascii.space and unit <> std.json.__ascii.line_feed and unit <> std.json.__ascii.carriage_return and unit <> std.json.__ascii.tab then
						return
					endif
					pos = pos + 1
				wend
			else
				' The next token is what follows the space
				if pos < input.size( ) and is_space( input[pos] as UInt8 ) then
					pos = index.find( input, pos )
				endif
			endwhen
		endfunction

		private function is_space( unit as UInt8 ) as Boolean
			return unit = std.json.__ascii.space or unit = std.json.__ascii.line_feed or unit = std.json.__ascii.carriage_return or unit = std.json.__ascii.tab
		endfunction

		' The byte at pos, which there has to be
		private function current( ) as UInt8
			if pos >= input.size( ) then
				throw error( std.json.ParseReason.unexpected_end, "The text ends early" )
			endif
			return input[pos] as UInt8
		endfunction

		' The first byte of what follows any space
		private function next_unit( ) as UInt8
			skip_space( )
			return current( )
		endfunction

		private function is_digit( unit as UInt8 ) as Boolean
			return unit >= std.json.__ascii.digit_0 and unit <= std.json.__ascii.digit_9
		endfunction

		private function fraction_and_exponent( )
			if pos < input.size( ) and ( input[pos] as UInt8 ) = std.json.__ascii.dot then
				pos = pos + 1
				digits( )
			endif
			if pos < input.size( ) and ( ( input[pos] as UInt8 ) = std.json.__ascii.lower_e or ( input[pos] as UInt8 ) = std.json.__ascii.upper_e ) then
				pos = pos + 1
				if pos < input.size( ) and ( ( input[pos] as UInt8 ) = std.json.__ascii.plus or ( input[pos] as UInt8 ) = std.json.__ascii.minus ) then
					pos = pos + 1
				endif
				digits( )
			endif
		endfunction

		' One digit or more
		private function digits( )
			if not is_digit( current( ) ) then
				throw error( std.json.ParseReason.invalid_number, "Expected a digit" )
			endif
			while pos < input.size( ) and is_digit( input[pos] as UInt8 )
				pos = pos + 1
			wend
		endfunction

		private function literal( readonly word as String )
			foreach byte in std.as_bytes( word )
				if current( ) <> ( byte as UInt8 ) then
					throw error( std.json.ParseReason.unexpected_token, "Expected " + word )
				endif
				pos = pos + 1
			next
		endfunction

		' The code point of an escape, from its \
		private function escape( ) as Int64
			pos = pos + 1
			var unit = current( )
			pos = pos + 1
			if unit = std.json.__ascii.quote or unit = std.json.__ascii.backslash or unit = std.json.__ascii.slash then
				return unit as Int64
			elseif unit = std.json.__ascii.lower_b then
				return std.json.__ascii.backspace as Int64
			elseif unit = std.json.__ascii.lower_f then
				return std.json.__ascii.form_feed as Int64
			elseif unit = std.json.__ascii.lower_n then
				return std.json.__ascii.line_feed as Int64
			elseif unit = std.json.__ascii.lower_r then
				return std.json.__ascii.carriage_return as Int64
			elseif unit = std.json.__ascii.lower_t then
				return std.json.__ascii.tab as Int64
			elseif unit = std.json.__ascii.lower_u then
				var code = hex4( )
				' Above U+FFFF is written as a pair of surrogates: U+D800 to U+DBFF,
				' then U+DC00 to U+DFFF
				if code >= 55296 and code < 56320 then
					var low = 0
					if current( ) = std.json.__ascii.backslash then
						pos = pos + 1
						if current( ) = std.json.__ascii.lower_u then
							pos = pos + 1
							low = hex4( )
						endif
					endif
					if low < 56320 or low >= 57344 then
						throw error( std.json.ParseReason.invalid_string, "A surrogate is without its pair" )
					endif
					code = 65536 + ( code - 55296 ) * 1024 + ( low - 56320 )
				elseif code >= 56320 and code < 57344 then
					throw error( std.json.ParseReason.invalid_string, "A surrogate is without its pair" )
				endif
				return code
			endif
			throw error( std.json.ParseReason.invalid_string, "Not an escape" )
		endfunction

		private function hex4( ) as Int64
			var result = 0
			for _ = 0 to 4
				var unit = current( )
				var digit = 0
				if is_digit( unit ) then
					digit = ( unit - std.json.__ascii.digit_0 ) as Int64
				elseif unit >= std.json.__ascii.upper_a and unit <= std.json.__ascii.upper_f then
					digit = ( unit - std.json.__ascii.upper_a ) as Int64 + 10
				elseif unit >= std.json.__ascii.lower_a and unit <= std.json.__ascii.lower_f then
					digit = ( unit - std.json.__ascii.lower_a ) as Int64 + 10
				else
					throw error( std.json.ParseReason.invalid_string, "Expected four hexadecimal digits" )
				endif
				result = result * 16 + digit
				pos = pos + 1
			next
			return result
		endfunction

		private function put_byte( text as Byte[] mutable, value as Int64 )
			var unit = value as UInt8
			text.append( unit as Byte )
		endfunction

		private function append_code( text as Byte[] mutable, code as Int64 )
			if code < 128 then
				put_byte( text, code )
			elseif code < 2048 then
				put_byte( text, ( 192 + code / 64 ) )
				put_byte( text, ( 128 + code % 64 ) )
			elseif code < 65536 then
				put_byte( text, ( 224 + code / 4096 ) )
				put_byte( text, ( 128 + code / 64 % 64 ) )
				put_byte( text, ( 128 + code % 64 ) )
			else
				put_byte( text, ( 240 + code / 262144 ) )
				put_byte( text, ( 128 + code / 4096 % 64 ) )
				put_byte( text, ( 128 + code / 64 % 64 ) )
				put_byte( text, ( 128 + code % 64 ) )
			endif
		endfunction
	endclass

	' Reads by looking at each byte
	alias Reader = std.json.BasicReader( of std.json.__NoIndex )

	' Reads with an index of where the tokens are, which passes over space and
	' skipped values quickly.  Of a skipped string, number or literal only its
	' first byte is checked
	alias SimdReader = std.json.BasicReader( of std.json.__TokenIndex )
endnamespace

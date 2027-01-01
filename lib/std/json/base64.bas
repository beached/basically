' Base64 as RFC 4648 has it, with padding, which is what Byte arrays are in JSON
namespace std.json
	' The character for a number of 6 bits
	function __base64_char( value as Int64 ) as UInt8
		if value < 26 then
			return ( 65 + value ) as UInt8
		elseif value < 52 then
			return ( 71 + value ) as UInt8
		elseif value < 62 then
			return ( value - 4 ) as UInt8
		elseif value = 62 then
			return 43u8
		endif
		return 47u8
	endfunction

	' The number a character is for, or -1
	function __base64_value( unit as Int64 ) as Int64
		if unit >= 65 and unit <= 90 then
			return unit - 65
		elseif unit >= 97 and unit <= 122 then
			return unit - 71
		elseif unit >= 48 and unit <= 57 then
			return unit + 4
		elseif unit = 43 then
			return 62
		elseif unit = 47 then
			return 63
		endif
		return -1
	endfunction

	unsafe function __base64_encode( readonly bytes ) as String
		var count = bytes.size( )
		var text = Byte[( count + 2 ) / 3 * 4]
		var at = 0
		for n = 0 to count step 3
			var group = 0
			for i = 0 to 3
				group = group * 256
				if n + i < count then
					group = group + ( bytes[n + i] as UInt8 ) as Int64
				endif
			next
			var shift = 262144
			for i = 0 to 4
				' One byte is two characters, and two are three
				if n + i <= count then
					text[at] = __base64_char( group / shift % 64 ) as Byte
				else
					text[at] = 61u8 as Byte
				endif
				at = at + 1
				shift = shift / 64
			next
		next
		return String( text, std.optimization.promise_valid_data )
	endfunction

	' Whether text is base64, and then its bytes.  Only the one spelling of some
	' bytes is taken: the bits that the padding leaves over are 0
	function __base64_decode( readonly text as String, bytes as Byte[] mutable ) as Boolean
		var units = std.as_bytes( text )
		var count = units.size( )
		if count % 4 <> 0 then
			return false
		endif
		var padding = 0
		while padding < 2 and padding < count
			if ( units[count - 1 - padding] as UInt8 ) <> 61u8 then
				break
			endif
			padding = padding + 1
		wend
		bytes.resize( count / 4 * 3 - padding )
		var at = 0
		for n = 0 to count step 4
			var group = 0
			for i = 0 to 4
				var value = 0
				if n + i < count - padding then
					value = __base64_value( ( units[n + i] as UInt8 ) as Int64 )
					if value < 0 then
						return false
					endif
				endif
				group = group * 64 + value
			next
			var shift = 65536
			for i = 0 to 3
				if at < bytes.size( ) then
					bytes[at] = ( ( group / shift % 256 ) as UInt8 ) as Byte
					at = at + 1
				elseif group / shift % 256 <> 0 then
					return false
				endif
				shift = shift / 256
			next
		next
		return true
	endfunction
endnamespace

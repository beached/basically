' PROVIDES: std.json.__ascii
' The bytes of the characters that JSON text is read and written by, each
' written as the character it is
namespace std.json.__ascii
	function __unit( readonly text as String ) as UInt8
		return std.as_bytes( text )[0] as UInt8
	endfunction

	function __byte_len( readonly text as String ) as Int64
		return std.as_bytes( text ).size( )
	endfunction
endnamespace

namespace std.json
	unsafe function __bytes_match_text( readonly bytes as View( of Byte[] ), readonly expected as String ) as Boolean
		return expected.__IsText( bytes.__Data( ), bytes.size( ) )
	endfunction
endnamespace

namespace std.json.__ascii

	const space = __unit( " " )
	const tab = __unit( "\t" )
	const line_feed = __unit( "\n" )
	const carriage_return = __unit( "\r" )
	const backspace = __unit( "\b" )
	const form_feed = __unit( "\f" )

	const quote = __unit( "\"" )
	const backslash = __unit( "\\" )
	const slash = __unit( "/" )
	const comma = __unit( "," )
	const open_bracket = __unit( "[" )
	const close_bracket = __unit( "]" )
	const open_brace = __unit( "{" )
	const close_brace = __unit( "}" )
	const colon = __unit( ":" )

	const plus = __unit( "+" )
	const minus = __unit( "-" )
	const dot = __unit( "." )
	const digit_0 = __unit( "0" )
	const digit_9 = __unit( "9" )

	const lower_a = __unit( "a" )
	const lower_b = __unit( "b" )
	const lower_e = __unit( "e" )
	const lower_f = __unit( "f" )
	const lower_n = __unit( "n" )
	const lower_r = __unit( "r" )
	const lower_t = __unit( "t" )
	const lower_u = __unit( "u" )
	const upper_a = __unit( "A" )
	const upper_e = __unit( "E" )
	const upper_f = __unit( "F" )
endnamespace

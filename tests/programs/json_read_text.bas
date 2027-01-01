' EXPECT: exit 0
' OUTPUT: done
' read_text lends the text of a string, decoded when it has escapes, and gives
' what work gives.  Both readers have it, and reading goes on after it
import std.json

function Check( readonly got as String, readonly wanted as String )
	if got <> wanted then
		std.io.println( "failed: \"{}\" is not \"{}\"", got, wanted )
	endif
endfunction

function Text( readonly bytes as View( of Byte[] ) ) as String
	var copy = Byte[0]
	for n = 0 to bytes.size( )
		copy.append( bytes[n] )
	next
	return String( copy )
endfunction

' The strings of an array, each from read_text
class Joined
	function write( of O, C )( out as O mutable, readonly value as String, _ as C )
		out.write_string( value )
	endfunction

	function parse( of R, C )( _ as Type const, reader as R mutable, _ as C ) as String
		return reader.read_text( function( bytes )
			return Text( bytes )
		endfunction )
	endfunction
endclass

const joined = Joined( )

class Kept
	@joined var first = ""
	@joined var second = ""
	var after = 0
endclass

function Main( _ as String[] ) as Int32
	var text = "[\"plain\",\"a\\\"b\\u00e9\\n\",\"\",\"é and text long enough to be more than a block of 32 bytes\"]"
	var wanted = { "plain", "a\"bé\n", "", "é and text long enough to be more than a block of 32 bytes" }
	var reader = std.json.Reader( std.as_bytes( text ) )
	reader.begin_array( )
	var n = 0
	var total = 0
	while reader.has_element( )
		var size = reader.read_text( function( bytes )
			Check( Text( bytes ), wanted[n] )
			return bytes.size( )
		endfunction )
		total = total + size
		n = n + 1
	wend
	reader.finish( )

	var seen = 0
	var again = std.json.Reader( std.as_bytes( text ) )
	again.begin_array( )
	while again.has_element( )
		' work need not give anything
		again.read_text( function( bytes )
			seen = seen + bytes.size( )
		endfunction )
	wend
	if seen <> total then
		std.io.println( "failed: {} and {} bytes", seen, total )
	endif

	' from_json reads with std.json.SimdReader
	var kept = std.json.from_json( Kept, "{\"first\":\"a plain one\",\"second\":\"tab\\there\",\"after\":7}" )
	Check( kept.first, "a plain one" )
	Check( kept.second, "tab\there" )
	if kept.after <> 7 then
		std.io.println( "failed: after is {}", kept.after )
	endif

	try
		_ = std.json.from_json( Kept, "{\"first\":1,\"second\":\"\",\"after\":7}" )
		std.io.println( "failed: a number was read as text" )
	catch( e as std.json.ParseError )
		_ = e
	endtry
	std.io.println( "done" )
	return 0
endfunction

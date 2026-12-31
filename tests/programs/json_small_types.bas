' EXPECT: exit 0
' OUTPUT: {"letter":"A","point":"é","byte":200,"bytes":"aGVsbG8=","fixed":"AQID","none":""}
' OUTPUT: true hello
' OUTPUT: 2 {"x":true}
' OUTPUT: true
' OUTPUT: [1,2,3] [2,3] "aGk=" "text"
' OUTPUT: "f" "Zg==" "Zm8=" "Zm9v"
' OUTPUT: 0 invalid_base64
' OUTPUT: 0 invalid_base64
' OUTPUT: 0 invalid_base64
' OUTPUT: 0 wrong_size
' OUTPUT: 0 wrong_size
' OUTPUT: 0 wrong_size
' OUTPUT: not written
' Characters, bytes and views
import std.char8_view
import std.hash_map
import std.json

class Small
	var letter as Char8
	var point as CodePoint
	var byte as Byte
	var bytes as Byte[]
	var fixed as Byte[const 3]
	var none as Byte[]
endclass

function check( T as Type const, readonly text )
	try
		_ = std.json.parse( T, text )
		std.io.println( "read" )
	catch( e as std.json.ParseError )
		std.io.println( "{} {}", e.offset, e.reason )
	endtry
endfunction

function bytes_of( readonly text as String ) as Byte[]
	var result as Byte[]
	foreach unit in std.as_bytes( text )
		result.append( unit )
	next
	return result
endfunction

function Main( ) as Int32
	var text = "{\"letter\":\"A\",\"point\":\"é\",\"byte\":200,\"bytes\":\"aGVsbG8=\",\"fixed\":\"AQID\",\"none\":\"\"}"
	var small = std.json.parse( Small, text )
	var written = std.json.to_string( small )
	std.io.println( written )
	var hello = std.json.to_string( small.bytes ) = std.json.to_string( bytes_of( "hello" ) )
	var said = "?"
	if hello then
		said = "hello"
	endif
	std.io.println( "{} {}", written = text, said )

	var points = std.json.parse( std.HashMap( of CodePoint, Int64 ), "{\"é\":1}" )
	points[CodePoint( "a" )] = 0
	var units = std.json.parse( std.HashMap( of Char8, Boolean ), "{\"x\":true}" )
	var both = std.json.to_string( points )
	var ordered = std.json.parse( std.HashMap( of CodePoint, Int64 ), both ) = points
	std.io.println( "{} {}", points.size( ), std.json.to_string( units ) )
	std.io.println( "{}", ordered )

	var numbers = { 1, 2, 3 }
	var hi = bytes_of( "hi" )
	var digits = bytes_of( "text" )
	var view = std.Char8View( digits )
	std.io.println( "{} {} {} {}", std.json.to_string( numbers.view( ) ), std.json.to_string( numbers.view( 1, 2 ) ), std.json.to_string( hi.view( ) ), std.json.to_string( view ) )
	std.io.println( "{} {} {} {}", std.json.to_string( "f" ), std.json.to_string( bytes_of( "f" ) ), std.json.to_string( bytes_of( "fo" ) ), std.json.to_string( bytes_of( "foo" ) ) )

	check( Byte[], "\"Zg=\"" )
	check( Byte[], "\"Zh==\"" )
	check( Byte[], "\"Z===\"" )
	check( Byte[const 3], "\"Zm8=\"" )
	check( CodePoint, "\"ab\"" )
	check( Char8, "\"é\"" )
	try
		var high = std.json.parse( String, "\"é\"" ).code_units( )[0]
		_ = std.json.to_string( high )
		std.io.println( "written" )
	catch( e as std.json.Error )
		_ = e
		std.io.println( "not written" )
	endtry
	return 0
endfunction

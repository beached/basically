' EXPECT: exit 0
' OUTPUT: {"one":"é","list":["a","🇨🇦"],"by":{"é":1}}
' OUTPUT: true
' OUTPUT: 7 wrong_size
' OUTPUT: 7 wrong_size
' A std.Char is a string of one character, which can be more than one code point
import std.hash_map
import std.json

class Holder
	var one as std.Char
	var list as std.Char[]
	var by as std.HashMap( of std.Char, Int64 )
endclass

function check( readonly text as String )
	try
		_ = std.json.from_json( Holder, text )
		std.io.println( "read" )
	catch( e as std.json.ParseError )
		std.io.println( "{} {}", e.offset, e.reason )
	endtry
endfunction

function Main( ) as Int32
	var text = "{\"one\":\"é\",\"list\":[\"a\",\"🇨🇦\"],\"by\":{\"é\":1}}"
	var holder = std.json.from_json( Holder, text )
	var written = std.json.to_json( holder )
	std.io.println( written )
	std.io.println( "{}", written = text )
	check( "{\"one\":\"ab\",\"list\":[],\"by\":{}}" )
	check( "{\"one\":\"\",\"list\":[],\"by\":{}}" )
	return 0
endfunction

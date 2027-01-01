' EXPECT: exit 0
' OUTPUT: {"-5":"x"} x
' OUTPUT: {"true":1} 1
' OUTPUT: {"b":10} 10
' OUTPUT: {"dark red":10} 10
' OUTPUT: 1 invalid_number
' OUTPUT: 1 number_out_of_range
' OUTPUT: 1 unknown_enumerator
' OUTPUT: 1 unknown_enumerator
' OUTPUT: 1 unexpected_token
' OUTPUT: 1 2
' OUTPUT: {"b":1} 1
' A std.HashMap with keys other than String: the key is in quotes
import std.hash_map
import std.json

enum Plain
	a
	b
endenum

@std.json.enum_string
enum Color
	@std.json.name( "dark red" ) red
	blue
endenum

@std.json.enum_string_or_number
enum Loose
	a
	b
endenum

function round( T as Type const, readonly text as String, readonly key )
	var map = std.json.from_json( T, text )
	var written = std.json.to_json( map )
	std.io.println( "{} {}", written, map[key] )
endfunction

function check( T as Type const, readonly text )
	try
		_ = std.json.from_json( T, text )
		std.io.println( "read" )
	catch( e as std.json.ParseError )
		std.io.println( "{} {}", e.offset, e.reason )
	endtry
endfunction

function Main( ) as Int32
	round( std.HashMap( of Int8, String ), "{\"-5\":\"x\"}", -5 as Int8 )
	round( std.HashMap( of Boolean, Int64 ), "{\"true\":1}", True )
	round( std.HashMap( of Plain, Int64 ), "{\"b\":10}", Plain.b )
	round( std.HashMap( of Color, Int64 ), "{\"dark red\":10}", Color.red )
	check( std.HashMap( of Int64, Int64 ), "{\"01\":1}" )
	check( std.HashMap( of Int8, Int64 ), "{\"300\":1}" )
	check( std.HashMap( of Plain, Int64 ), "{\"7\":1}" )
	check( std.HashMap( of Color, Int64 ), "{\"1\":1}" )
	check( std.HashMap( of Boolean, Int64 ), "{\"yes\":1}" )
	var same = std.json.from_json( std.HashMap( of Int64, Int64 ), "{\"1\":1,\"1\":2}" )
	std.io.println( "{} {}", same.size( ), same[1] )
	round( std.HashMap( of Loose, Int64 ), "{\"1\":1}", Loose.b )
	return 0
endfunction

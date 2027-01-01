' EXPECT: exit 0
' OUTPUT: {} {"only \"one\"":[1,2]}
' OUTPUT: {"colors":{"sky":"blue"},"grid":[[1,2],[3,4]]}
' OUTPUT: blue 4 3
' OUTPUT: 2 1 0
' OUTPUT: true
' OUTPUT: 1 2
' OUTPUT: 5 wrong_size
' OUTPUT: 7 wrong_size
' OUTPUT: 0 unexpected_token
' std.HashMap as an object, and fixed size arrays
import std.hash_map
import std.json

enum Color
	red
	blue
endenum

class Board
	@std.json.enum_string var colors as std.HashMap( of String, Color )
	var grid as Int64[const 2][]
endclass

function check( T as Type const, readonly text )
	try
		_ = std.json.from_json( T, text )
		std.io.println( "read {}", std.refl.typename( T ) )
	catch( e as std.json.ParseError )
		std.io.println( "{} {}", e.offset, e.reason )
	endtry
endfunction

function Main( ) as Int32
	var lists as std.HashMap( of String, Int64[] )
	var empty = std.json.to_json( lists )
	lists["only \"one\""] = { 1, 2 }
	std.io.println( "{} {}", empty, std.json.to_json( lists ) )

	var board as Board
	board.colors["sky"] = Color.blue
	board.grid = { { 1, 2 }, { 3, 4 } }
	var text = std.json.to_json( board )
	std.io.println( text )

	var back = std.json.from_json( Board, text )
	std.io.println( "{} {} {}", back.colors["sky"], back.grid[1][1], back.grid[1][0] )

	var counts = std.json.from_json( std.HashMap( of String, Int64 ), " { \"b\" : 2 , \"a\" : 1 } " )
	std.io.println( "{} {} {}", counts["b"], counts["a"], counts.value_or( "c", 0 ) )

	var pretty = std.json.PrettyWriter( of String )( "" )
	pretty.write_value( lists )
	std.io.println( pretty.output.out = "{\n  \"only \\\"one\\\"\": [\n    1,\n    2\n  ]\n}" )

	' A map uses the last of a key, as assigning does
	var twice = std.json.from_json( std.HashMap( of String, Int64 ), "{\"a\":1,\"a\":2}" )
	std.io.println( "{} {}", twice.size( ), twice["a"] )
	check( Int64[const 3], "[1,2]" )
	check( Int64[const 3], "[1,2,3,4]" )
	check( std.HashMap( of String, Int64 ), "[]" )
	return 0
endfunction

' EXPECT: exit 0
' OUTPUT: {"a":1}
' OUTPUT: [{"k":"a","v":1}]
' OUTPUT: "29/02/2024"
' OUTPUT: 29
' OUTPUT: ["1.50","NaN"]
' OUTPUT: 2 1.5
' OUTPUT: [["a","red"]]
' OUTPUT: ["red",null]
' OUTPUT: [1,2] [[1],[2]]
' OUTPUT: {"f":1} {"x":1}
' OUTPUT: 7 3
' OUTPUT: [{"a":1},"2",["3","4"],"red"]
' OUTPUT: {"n":[["a",1]]}
' Mappings and options given to a call, which work as a member's annotations do
import std.json
import std.json_date
import std.time
import std.calendar
import std.hash_map

enum Color
	red
endenum

class Foo
	var x = 1
endclass

customize std.json.Mapping( of Foo ) as Short
	@std.json.name( "f" ) member x
endcustomize

function Main( ) as Int32
	var scores = std.HashMap( of String, Int64 )( )
	scores["a"] = 1
	std.io.println( std.json.to_json( scores, std.json.map ) )
	std.io.println( std.json.to_json( scores, std.json.entries( "k", "v" ) ) )

	var day = std.calendar.YearMonthDay( 2024, 2, 29 ) as std.time.SysDays
	var text = std.json.to_json( day, std.json.date( "%d/%m/%Y" ) )
	std.io.println( text )
	var back = std.json.from_json( std.time.SysDays, text, std.json.date( "%d/%m/%Y" ) )
	std.io.println( std.calendar.YearMonthDay( back ).day( ) )

	var prices = { 1.5, 0.0 / 0.0 }
	std.io.println( std.json.to_json( prices, std.json.quoted, std.json.decimal( 2 ), std.json.allow_nan ) )
	var read = std.json.from_json( Float64[], "[\"1.5\",\"NaN\"]", std.json.quoted, std.json.allow_nan )
	std.io.println( "{} {}", read.size( ), read[0] )

	' Several, each used for what it takes
	var pairs = std.HashMap( of String, Color )( )
	pairs["a"] = Color.red
	std.io.println( std.json.to_json( pairs, std.json.pairs, std.json.enum_string ) )
	var maybe as Optional( of Color )[]
	maybe.append( Optional( of Color )( Color.red ) )
	maybe.append( Optional( of Color )( ) )
	std.io.println( std.json.to_json( maybe, std.json.enum_string ) )

	' The writer's value classes
	var numbers = { 1, 2 }
	var grid = { { 1 }, { 2 } }
	std.io.println( "{} {}", std.json.to_json( numbers, std.json.array( std.json.signed ) ), std.json.to_json( grid, std.json.array( std.json.array( std.json.signed ) ) ) )

	' A type is still a named alternative
	std.io.println( "{} {}", std.json.to_json( Foo( ), Short ), std.json.to_json( Foo( ) ) )

	var sink = ""
	std.json.write( sink, 7, std.json.number_or_quoted )
	std.io.println( "{} {}", sink, std.json.from_json( Int64, "\"3\"", std.json.quoted ) )

	var w = std.json.Writer( of String )( "" )
	w.open_array( )
	w.write_value( scores, std.json.map )
	w.write_value( 2, std.json.quoted )
	var more = { 3, 4 }
	w.write_value( more, std.json.quoted )
	w.write_value( Color.red, std.json.enum_string )
	w.close_array( )
	std.io.println( w.output.out )
	var members = std.json.Writer( of String )( "" )
	members.open_object( )
	members.write_key_value( "n", scores, std.json.pairs )
	members.close_object( )
	std.io.println( members.output.out )
	return 0
endfunction

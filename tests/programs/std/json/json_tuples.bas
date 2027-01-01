' EXPECT: exit 0
' OUTPUT: [1,"a",[2.5,null],{"x":3}]
' OUTPUT: true
' OUTPUT: [["a",1],["a",2]] 2
' OUTPUT: {"seen":["2024-02-29",["2024-03-01"]],"color":["blue",1]}
' OUTPUT: true
' OUTPUT: 5 wrong_size
' OUTPUT: 7 wrong_size
' OUTPUT: 1 unexpected_token
' OUTPUT: 0 unexpected_token
' A std.Tuple is an array of its elements
import std.calendar
import std.json
import std.json_date
import std.tuple

class Point
	var x = 0
endclass

@std.json.enum_string
enum Color
	red
	blue
endenum

alias Inner = std.Tuple( of Float64, Int64[] )
alias Whole = std.Tuple( of Int64, String, std.Tuple( of Float64, Optional( of Int64 ) ), Point )
alias Pair = std.Tuple( of String, Int64 )
alias Dates = std.Tuple( of std.calendar.YearMonthDay, std.calendar.YearMonthDay[] )

class Holder
	@std.json.date var seen as Dates
	var color as std.Tuple( of Color, Int64 )
endclass

function check( T as Type const, readonly text )
	try
		_ = std.json.from_json( T, text )
		std.io.println( "read" )
	catch( e as std.json.ParseError )
		std.io.println( "{} {}", e.offset, e.reason )
	endtry
endfunction

function Main( ) as Int32
	var text = "[1,\"a\",[2.5,null],{\"x\":3}]"
	var whole = std.json.from_json( Whole, text )
	var written = std.json.to_json( whole )
	std.io.println( written )
	std.io.println( "{}", written = text )

	var pairs = std.json.from_json( Pair[], "[[\"a\",1],[\"a\",2]]" )
	std.io.println( "{} {}", std.json.to_json( pairs ), pairs.size( ) )

	var holder = std.json.from_json( Holder, "{\"seen\":[\"2024-02-29\",[\"2024-03-01\"]],\"color\":[\"blue\",1]}" )
	var holder_text = std.json.to_json( holder )
	std.io.println( holder_text )
	std.io.println( "{}", std.json.to_json( std.json.from_json( Holder, holder_text ) ) = holder_text )

	check( Pair, "[\"a\"]" )
	check( Pair, "[\"a\",1,2]" )
	check( Pair, "[1,\"a\"]" )
	check( Pair, "{\"a\":1}" )
	return 0
endfunction

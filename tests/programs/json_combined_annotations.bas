' EXPECT: exit 0
' OUTPUT: {"scores":[{"key":"bo","value":"5"}],"dates":[{"key":"bo","value":"29/02/2024"}],"numbers":[{"name":"7","score":"2.50"}],"shifts":{"a":"01/03/2024","a":"02/03/2024"},"mixed":["29/02/2024","3"]}
' OUTPUT: true
' A layout and what is done to the values, on one member.  Each annotation is
' for what it can apply to
import std.calendar
import std.hash_map
import std.json
import std.json_date
import std.tuple

class A
	@std.json.entries
	@std.json.quoted
	var scores as std.HashMap( of String, Int64 )

	@std.json.date( "%d/%m/%Y" )
	@std.json.entries
	var dates as std.HashMap( of String, std.calendar.YearMonthDay )

	@std.json.quoted
	@std.json.entries( "name", "score" )
	@std.json.decimal( 2 )
	var numbers as std.HashMap( of Int64, Float64 )

	@std.json.map
	@std.json.date( "%d/%m/%Y" )
	var shifts as std.Tuple( of String, std.calendar.YearMonthDay )[]

	@std.json.quoted
	@std.json.date( "%d/%m/%Y" )
	var mixed as std.Tuple( of std.calendar.YearMonthDay, Int64 )
endclass

function Main( ) as Int32
	var text = "{\"scores\":[{\"key\":\"bo\",\"value\":\"5\"}],\"dates\":[{\"key\":\"bo\",\"value\":\"29/02/2024\"}],\"numbers\":[{\"name\":\"7\",\"score\":\"2.50\"}],\"shifts\":{\"a\":\"01/03/2024\",\"a\":\"02/03/2024\"},\"mixed\":[\"29/02/2024\",\"3\"]}"
	var a = std.json.from_json( A, text )
	var written = std.json.to_json( a )
	std.io.println( written )
	std.io.println( "{}", written = text )
	return 0
endfunction

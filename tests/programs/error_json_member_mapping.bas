' EXPECT: error which takes nothing in its Int64
import std.json
import std.json_date

class Point
	@std.json.date( "%F" ) var x = 1
endclass

function Main( ) as Int32
	std.io.println( std.json.to_string( Point( ) ) )
	return 0
endfunction

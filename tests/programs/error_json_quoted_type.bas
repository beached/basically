' EXPECT: error has an option for numbers, and its std.String holds none
import std.json

class Point
	@std.json.quoted var x = "a"
endclass

function Main( ) as Int32
	std.io.println( std.json.to_string( Point( ) ) )
	return 0
endfunction

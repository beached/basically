' EXPECT: error holds no enum
import std.json

class Point
	@std.json.enum_string var x = 1
endclass

function Main( ) as Int32
	std.io.println( std.json.to_string( Point( ) ) )
	return 0
endfunction

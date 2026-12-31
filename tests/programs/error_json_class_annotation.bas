' EXPECT: error has an annotation that goes on a member
import std.json

@std.json.write_null class Point
	var x = 1
endclass

function Main( ) as Int32
	std.io.println( std.json.to_string( Point( ) ) )
	return 0
endfunction

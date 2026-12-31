' EXPECT: error reflect and reflect_all go on the class
import std.json

class Point
	var x = 1
endclass

@std.json.reflect customize std.json.Mapping( of Point )
	member x
endcustomize

function Main( ) as Int32
	std.io.println( std.json.to_string( Point( ) ) )
	return 0
endfunction

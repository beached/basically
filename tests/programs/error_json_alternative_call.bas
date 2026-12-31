' EXPECT: error which cannot hold one
import std.json

class Point
	var x = 1
endclass

class Other
	var y = 2
endclass

customize std.json.Mapping( of Other ) as Short
	@std.json.name( "s" ) member y
endcustomize

function Main( ) as Int32
	std.io.println( std.json.to_string( Point( ), Short ) )
	return 0
endfunction

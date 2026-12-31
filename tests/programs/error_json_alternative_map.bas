' EXPECT: error which cannot hold one
import std.hash_map
import std.json

class Other
	var y = 2
endclass

customize std.json.Mapping( of Other ) as Short
	@std.json.name( "s" ) member y
endcustomize

function Main( ) as Int32
	var map as std.HashMap( of String, Int64 )
	std.io.println( std.json.to_string( map, Short ) )
	return 0
endfunction

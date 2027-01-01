' EXPECT: error which cannot hold one
import std.json

class Other
	var y = 2
endclass

customize std.json.Mapping( of Other ) as Short
	@std.json.name( "s" ) member y
endcustomize

class Point
	@std.json.use( of Short )( ) var x = 1
endclass

function Main( ) as Int32
	_ = std.json.from_json( Point, "{\"x\":1}" )
	return 0
endfunction

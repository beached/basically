' EXPECT: error has two members with the key "width"
import std.json

class Box
	var width = 1
	var height = 2
endclass

customize std.json.Mapping( of Box )
	member width

	@std.json.name( "width" ) function area( readonly box as Box ) as Int64
		return box.width * box.height
	endfunction
endcustomize

function Main( ) as Int32
	std.io.println( std.json.to_string( Box( ) ) )
	return 0
endfunction

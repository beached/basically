' EXPECT: error as_value goes on a class or a block, not on
import std.json

class Box
	var x = 1
endclass

customize std.json.Mapping( of Box )
	@std.json.as_value
	function x( readonly box as Box ) as Int64
		return box.x
	endfunction
endcustomize

function Main( ) as Int32
	std.io.println( std.json.to_json( Box( ) ) )
	return 0
endfunction

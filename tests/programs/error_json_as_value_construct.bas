' EXPECT: error without a construct in its std.json.Mapping block
import std.json

class Box
	var x = 1
endclass

@std.json.as_value
customize std.json.Mapping( of Box )
	function x( readonly box as Box ) as Int64
		return box.x
	endfunction
endcustomize

function Main( ) as Int32
	_ = std.json.from_json( Box, "1" )
	return 0
endfunction

' EXPECT: error without a construct in its std.json.Mapping block
import std.json

class Box
	var x = 1
endclass

customize std.json.Mapping( of Box )
	@std.json.value
	function x( readonly box as Box ) as Int64
		return box.x
	endfunction
endcustomize

function Main( ) as Int32
	_ = std.json.parse( Box, "1" )
	return 0
endfunction

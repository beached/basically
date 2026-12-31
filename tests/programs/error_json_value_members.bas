' EXPECT: error makes it one value, so doubled would not be written
import std.json

class Box
	var x = 1
endclass

customize std.json.Mapping( of Box )
	@std.json.value
	function x( readonly box as Box ) as Int64
		return box.x
	endfunction

	function doubled( readonly box as Box ) as Int64
		return box.x * 2
	endfunction
endcustomize

function Main( ) as Int32
	std.io.println( std.json.to_string( Box( ) ) )
	return 0
endfunction

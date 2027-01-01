' EXPECT: error strict goes on a class or a block
import std.json

class Point
	@std.json.strict var x = 0
endclass

function Main( ) as Int32
	_ = std.json.from_json( Point, "{}" )
	return 0
endfunction

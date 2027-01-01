' EXPECT: error cannot be worked out while compiling
import std.json

class T
	@std.json.default_value( 3000000000 ) var x as Int32
endclass

function Main( ) as Int32
	_ = std.json.from_json( T, "{}" )
	return 0
endfunction

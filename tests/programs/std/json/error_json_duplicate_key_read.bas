' EXPECT: error has two members with the key "a"
import std.json

class Pair
	var a = 1
	@std.json.name( "a" ) var b = 2
endclass

function Main( ) as Int32
	_ = std.json.from_json( Pair, "{}" )
	return 0
endfunction

' EXPECT: error has two members with the key "a"
import std.json

class Pair
	var a = 1
	@std.json.name( "a" ) var b = 2
endclass

function Main( ) as Int32
	std.io.println( std.json.to_string( Pair( ) ) )
	return 0
endfunction

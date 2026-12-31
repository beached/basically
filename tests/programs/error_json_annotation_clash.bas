' EXPECT: error two annotations of a member are both for its
import std.hash_map
import std.json

class A
	@std.json.entries
	@std.json.pairs
	var scores as std.HashMap( of String, Int64 )
endclass

function Main( ) as Int32
	var a as A
	std.io.println( std.json.to_string( a ) )
	return 0
endfunction

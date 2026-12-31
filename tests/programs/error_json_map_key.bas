' EXPECT: error cannot write a key of type
import std.hash_map
import std.json
import std.tuple

class Id
	var n = 0
endclass

class Holder
	@std.json.map var items as std.Tuple( of Id, Int64 )[]
endclass

function Main( ) as Int32
	var h as Holder
	std.io.println( std.json.to_string( h ) )
	return 0
endfunction

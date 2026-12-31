' EXPECT: error has an option for floats
import std.bigint
import std.json_bigint
import std.json

class A
	@std.json.scientific var x as std.BigInt
endclass

function Main( ) as Int32
	var a as A
	std.io.println( std.json.to_string( a ) )
	return 0
endfunction

' EXPECT: error import std.json_bigint
import std.bigint
import std.json

function Main( ) as Int32
	var big as std.BigInt
	std.io.println( std.json.to_string( big ) )
	return 0
endfunction

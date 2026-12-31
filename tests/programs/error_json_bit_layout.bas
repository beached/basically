' EXPECT: error std.json has no layout for std.Bitset
import std.bitset
import std.json
import std.json_bitset

function Main( ) as Int32
	var bits as std.Bitset( of UInt8 )
	std.io.println( std.json.to_string( bits ) )
	return 0
endfunction

' EXPECT: error a call has enum_string, and its Int64 holds no enum
import std.json

function Main( ) as Int32
	std.io.println( std.json.to_json( 1, std.json.enum_string ) )
	return 0
endfunction

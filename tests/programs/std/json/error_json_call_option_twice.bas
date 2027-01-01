' EXPECT: error two options that are each other
import std.json

function Main( ) as Int32
	std.io.println( std.json.to_json( 1, std.json.quoted, std.json.number_or_quoted ) )
	return 0
endfunction

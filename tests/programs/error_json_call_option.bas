' EXPECT: error a call has an option for numbers, and its std.String holds none
import std.json

function Main( ) as Int32
	std.io.println( std.json.to_json( "a", std.json.quoted ) )
	return 0
endfunction

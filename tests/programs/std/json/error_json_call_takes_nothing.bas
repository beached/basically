' EXPECT: error which takes nothing in its Int64
import std.json

function Main( ) as Int32
	std.io.println( std.json.to_json( 1, std.json.map ) )
	return 0
endfunction

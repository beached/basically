' EXPECT: error a call is given std.String, which is not a mapping or an option
import std.json

function Main( ) as Int32
	std.io.println( std.json.to_json( 1, "quoted" ) )
	return 0
endfunction

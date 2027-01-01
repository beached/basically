' EXPECT: error is as_value, so x has no key
import std.json

@std.json.as_value
class Box
	@std.json.name( "y" ) var x = 1
endclass

function Main( ) as Int32
	std.io.println( std.json.to_json( Box( ) ) )
	return 0
endfunction

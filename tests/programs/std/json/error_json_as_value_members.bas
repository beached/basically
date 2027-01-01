' EXPECT: error needs exactly one member or function to write, and it has 2
import std.json

@std.json.as_value
class Box
	var x = 1
	var y = 2
endclass

function Main( ) as Int32
	std.io.println( std.json.to_json( Box( ) ) )
	return 0
endfunction

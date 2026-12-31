' EXPECT: error has an option for floats
import std.json

class A
	@std.json.decimal( 2 ) var x = 0
endclass

function Main( ) as Int32
	var a as A
	std.io.println( std.json.to_string( a ) )
	return 0
endfunction

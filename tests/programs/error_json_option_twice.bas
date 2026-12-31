' EXPECT: error has both quoted and number_or_quoted
import std.json

class A
	@std.json.quoted
	@std.json.number_or_quoted
	var x = 0
endclass

function Main( ) as Int32
	var a as A
	std.io.println( std.json.to_string( a ) )
	return 0
endfunction

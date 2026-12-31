' EXPECT: error has an annotation that goes on a member
import std.json

@std.json.quoted
class A
	var x = 0
endclass

function Main( ) as Int32
	var a as A
	std.io.println( std.json.to_string( a ) )
	return 0
endfunction

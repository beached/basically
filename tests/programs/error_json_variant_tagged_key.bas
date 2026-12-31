' EXPECT: error has two members with the key
import std.json

variant V
	A as Int64
	B
endvariant

class C
	var kind = 0
	@std.json.tagged( "kind" ) var held = V.B
endclass

function Main( ) as Int32
	var c as C
	std.io.println( std.json.to_string( c ) )
	return 0
endfunction

' EXPECT: error has a member with the key
import std.json

class C
	var type = 0
endclass

variant V
	A as C
	B
endvariant

@std.json.intrusive( "type" )
customize std.json.Mapping( of V )
endcustomize

function Main( ) as Int32
	std.io.println( std.json.to_string( V.B ) )
	return 0
endfunction

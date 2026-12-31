' EXPECT: error so it goes on a member
import std.json

variant V
	A as Int64
	B
endvariant

@std.json.tagged( "type" )
customize std.json.Mapping( of V )
endcustomize

function Main( ) as Int32
	std.io.println( std.json.to_string( V.B ) )
	return 0
endfunction

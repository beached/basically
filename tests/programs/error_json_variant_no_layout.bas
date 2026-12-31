' EXPECT: error has no layout for the variant V
import std.json

variant V
	A as Int64
	B
endvariant

function Main( ) as Int32
	std.io.println( std.json.to_string( V.B ) )
	return 0
endfunction

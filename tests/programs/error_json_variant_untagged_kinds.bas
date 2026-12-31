' EXPECT: error can be the same kind of JSON value
import std.json

variant V
	A as Int64
	B as Float64
endvariant

@std.json.untagged
customize std.json.Mapping( of V )
endcustomize

function Main( ) as Int32
	std.io.println( std.json.to_string( V.A( 1 ) ) )
	return 0
endfunction

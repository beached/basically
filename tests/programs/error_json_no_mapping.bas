' EXPECT: error std.json has no mapping for
import std.json

function Main( ) as Int32
	var lanes as std.simd.Float32x4
	std.io.println( std.json.to_string( lanes ) )
	return 0
endfunction

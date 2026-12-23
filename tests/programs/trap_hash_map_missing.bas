' EXPECT: trap
import std.hash_map

function Main( args as String[] ) as Int32
	var m as std.HashMap( of String, Int64 )
	m["a"] = 1
	std.io.println( m["b"] )
	return 0
endfunction

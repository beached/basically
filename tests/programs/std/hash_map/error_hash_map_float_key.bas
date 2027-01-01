' EXPECT: error In function Main: class std.HashMap needs std.is_hashable( K ), which is false for K = Float64
import std.hash_map

function Main( args as String[] ) as Int32
	var m as std.HashMap( of Float64, Int64 )
	return 0
endfunction

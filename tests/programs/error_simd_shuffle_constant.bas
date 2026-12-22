' EXPECT: error The lanes of std.simd.Shuffle must be constants
function Main( args as String[] ) as Int32
	var lane = 1
	var v = std.simd.Float32x4( 1.0 )
	var x = std.simd.Shuffle( v, lane, 0 )
	return 0
endfunction

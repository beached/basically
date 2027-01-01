' EXPECT: error A lane of a mask cannot be changed or passed as mutable; use std.simd.select to make another
function Main( args as String[] ) as Int32
	var m = std.simd.Int32x4( 1 ) = std.simd.Int32x4( 1 )
	m[0] = false
	return 0
endfunction

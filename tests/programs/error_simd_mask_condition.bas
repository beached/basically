' EXPECT: error An IF condition must be a Boolean, not std.simd.Booleanx4.  std.simd.Any and std.simd.All test a mask's lanes
function Main( args as String[] ) as Int32
	if std.simd.Int32x4( 1 ) = std.simd.Int32x4( 2 ) then
		return 1
	endif
	return 0
endfunction

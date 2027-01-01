' EXPECT: error can only have the suffix fp32 or fp64
function Main( _ as String[] ) as Int32
	std.io.println( "{}", 1.5i32 )
	return 0
endfunction

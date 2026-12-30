' EXPECT: error cannot have the suffix fp32 or fp64
function Main( _ as String[] ) as Int32
	std.io.println( "{}", &H1fp32 )
	return 0
endfunction

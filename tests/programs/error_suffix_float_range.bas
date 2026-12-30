' EXPECT: error out of range for Float32
function Main( _ as String[] ) as Int32
	std.io.println( "{}", 1e39fp32 )
	return 0
endfunction

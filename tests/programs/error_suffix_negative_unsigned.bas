' EXPECT: error A negative literal cannot be a UInt8
function Main( _ as String[] ) as Int32
	std.io.println( "{}", -1u8 )
	return 0
endfunction

' EXPECT: error the {...} number 2 is a std.String, but +, #, 0 and a type are for numbers
function Main( _ as String[] ) as Int32
	std.io.println( $"{1:x} {"s":x}" )
	return 0
endfunction

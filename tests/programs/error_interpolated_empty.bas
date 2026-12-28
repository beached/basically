' EXPECT: error A {...} in $"..." needs an expression
function Main( _ as String[] ) as Int32
	std.io.println( $"a {:>3}" )
	return 0
endfunction

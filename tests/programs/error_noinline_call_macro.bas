' EXPECT: error std.optimization.noinline cannot call a macro
macro one( ) as Int64
	return 1
endmacro

function Main( )
	_ = std.optimization.noinline( one( ) )
endfunction

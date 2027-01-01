' EXPECT: error declared noinline

noinline function Never( x as Int64 ) as Int64
	return x + 1
endfunction

function Main( ) as Int32
	var r = std.optimization.inline( Never( 5 ) )
	return r as Int32
endfunction

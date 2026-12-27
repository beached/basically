' EXPECT: error Only widening conversions are implicit
function narrow( x as Int8 ) as Int8
	return x
endfunction

function Main( _ as String[] ) as Int32
	std.io.println( "{}", narrow( 5i32 ) )
	return 0
endfunction

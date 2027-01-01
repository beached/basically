' EXPECT: trap
macro RequirePositive( x as Int64 ) as Int64
	pre( x > 0 )
	return x
endmacro

function Main( args as String[] ) as Int32
	var v = args.size( ) - 5
	return RequirePositive( v ) as Int32
endfunction

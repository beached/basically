' EXPECT: error abs is a lib function.  Calling it is an unsafe operation, so it can only be done in an unsafe function
declare function abs lib "c" ( n as Int32 ) as Int32

function Main( args as String[] ) as Int32
	return abs( -1 )
endfunction

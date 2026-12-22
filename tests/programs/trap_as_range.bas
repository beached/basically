' EXPECT: trap
function Main( args as String[] ) as Int32
	var x = Int32( 300 )
	return ( x as Int8 ) as Int32
endfunction

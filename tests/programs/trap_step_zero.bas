' EXPECT: trap
function Main( args as String[] ) as Int32
	var increment = Int32( 0 )
	for i = Int32( 0 ) to 10 step increment
	next
	return 0
endfunction

' EXPECT: error a case range's first value is larger than its last
function Main( args as String[] ) as Int32
	var n = Int32( 3 )
	switch n
	case 5 to 1
		return 1
	endswitch
	return 0
endfunction

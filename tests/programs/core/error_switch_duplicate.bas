' EXPECT: error A case value is listed more than once in a switch: 3
function Main( args as String[] ) as Int32
	var n = Int32( 3 )
	switch n
	case 1 to 3
		return 1
	case 3
		return 2
	endswitch
	return 0
endfunction

' EXPECT: error ME can only be used in the functions of a CLASS
function Main( args as String[] ) as Int32
	var x = me
	return 0
endfunction

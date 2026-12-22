' EXPECT: trap
' A Char is made from a string of exactly one
function Main( args as String[] ) as Int32
	var c = Char( "ab" )
	return 0
endfunction

' EXPECT: trap
' Units that are not valid UTF-8 are a precondition violation
function Main( args as String[] ) as Int32
	var s = String( { 97 as Char8, 255 as Char8 } )
	return 0
endfunction

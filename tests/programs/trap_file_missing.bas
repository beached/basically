' EXPECT: trap
' Opening a file that does not exist prints why, then stops the program, until
' the language has exceptions
function Main( args as String[] ) as Int32
	var text = ReadText( "this file does not exist.txt" )
	return 0
endfunction

' EXPECT: trap
' FLAGS: --allow-reserved
' Normalizing units that are not valid UTF-8 is a precondition violation
function Main( args as String[] ) as Int32
	var units = Char8[1]( 255 as Char8 )
	var normalized = __utf8proc_NFC( units )
	return 0
endfunction

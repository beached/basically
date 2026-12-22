' EXPECT: trap
' A start outside the text is a precondition violation
function Main( args as String[] ) as Int32
	var value = 0
	return std.numeric.from_chars( "12", value, 3 ).count as Int32
endfunction

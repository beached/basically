' EXPECT: trap
' FLAGS: -ftrapv
' With -ftrapv, + of what does not fit is a precondition violation
function Main( args as String[] ) as Int32
	var n = Int32.Max
	std.io.println( n + n )
	return 0
endfunction

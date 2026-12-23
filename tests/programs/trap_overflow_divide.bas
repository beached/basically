' EXPECT: trap
' FLAGS: -ftrapv
' The lowest value divided by -1 is one more than the highest
function Main( args as String[] ) as Int32
	var n = Int64.Min
	var by = -1
	std.io.println( n / by )
	return 0
endfunction

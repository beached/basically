' EXPECT: exit 0
' OUTPUT: 2 3
' FROM is a word only after a result type

function f( from as Int64 ) as Int64
	return from
endfunction

function Main( _ as String[] ) as Int32
	var from = f( 2 )
	std.io.dumpln( " ", from, f( from + 1 ) )
	return 0
endfunction

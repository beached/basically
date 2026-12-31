' EXPECT: exit 0
' OUTPUT: 42
' OUTPUT: 5 9
' OUTPUT: 42 5
' OUTPUT: 32 42
' A MutableView made from another borrows it until its own scope ends

function change( v as MutableView( of Int64[] ) )
	var sub = v.mutable_view( 1, 1 )
	sub[0] = 9
endfunction

function Main( _ as String[] ) as Int32
	var values = Int64[32]
	scope
		var w = values.mutable_view( 8, 16 )
		scope
			var sub = w.mutable_view( 2, 4 )
			sub[0] = 42
			std.io.println( sub[0] )
			var deeper = sub.mutable_view( 1, 2 )
			deeper[0] = 5
			change( deeper.mutable_view( ) )
			std.io.dumpln( " ", deeper[0], deeper[1] )
		endscope
		std.io.dumpln( " ", w[2], w[3] )
	endscope
	std.io.dumpln( " ", values.size( ), values[10] )
	return 0
endfunction

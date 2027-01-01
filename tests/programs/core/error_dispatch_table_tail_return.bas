' EXPECT: error tail_return needs a call of a Basically function or method
function Run( op as Int64 ) as Int64
	var d = std.make_dispatch_table(
		macro( ) as Int64
			return 1
		endmacro
	)
	tail_return d( op )
endfunction

function Main( ) as Int32
	return Run( 0 ) as Int32
endfunction

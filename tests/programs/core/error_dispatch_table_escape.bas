' EXPECT: error cannot be returned from a function
function MakeTable( )
	var x = 0
	var d = std.make_dispatch_table(
		macro( )
			x = x + 1
		endmacro
	)
	return d
endfunction

function Main( ) as Int32
	return 0
endfunction

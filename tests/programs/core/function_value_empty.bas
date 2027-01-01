' EXPECT: trap
' MESSAGE: a std.Function with nothing in it was called
function Main( ) as Int32
	var f as std.Function( of function( ) )
	f( )
	return 0
endfunction

' EXPECT: trap
' MESSAGE: ensure failure: x > 0: x must be positive in Main
function Main( args as String[] ) as Int32
	var x = ( args.size( ) as Int32 ) - 1
	std.ensure( x > 0, "x must be positive" )
	return 0
endfunction

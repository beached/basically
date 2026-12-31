' EXPECT: exit 0
' OUTPUT: Hello World
' The compiler used to crash on this, as the library has views with no variable
' behind them

import std.task

function Length( path as String ) as Int64
	return std.io.read_text( path ).size( )
endfunction

function Main( args as String[] ) as Int32
	std.io.println( "Hello World" )
	for i = 1 to args.size( ) - 1
		var path = args[i]
		std.io.println( Length( path ) )
	next
	return 0
endfunction

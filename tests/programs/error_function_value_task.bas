' EXPECT: error a std.Function cannot be sent to another thread
import std.task

function Main( ) as Int32
	var f = std.Function( of function( ) as Int64 )( function( ) 5 )
	var t = std.task.run( function( ) f( ) )
	std.io.println( "{}", t.take( ) )
	return 0
endfunction

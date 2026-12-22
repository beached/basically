' EXPECT: error needs std.task.__TakesNothing( F ), which is FALSE
function Main( args as String[] ) as Int32
	var t = std.task.Run( function( n as Int64 ) n )
	return 0
endfunction

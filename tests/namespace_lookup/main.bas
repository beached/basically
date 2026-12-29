import std.lookup

unsafe function Main( ) as Int32
	std.io.println( std.lookup.neighbour( ) )
	std.io.println( std.lookup.before_global( ) )
	std.io.println( std.lookup.child( ) )
	std.io.println( std.lookup.local( ) )
	std.io.println( std.lookup.inner.nearest( ) )
	std.io.println( std.lookup.inner.around( ) )
	std.io.println( std.lookup.has_process_id( ) )
	return 0
endfunction

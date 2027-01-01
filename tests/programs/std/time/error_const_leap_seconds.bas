' EXPECT: error it uses leap seconds
' A constant cannot be of the leap seconds of the machine that compiles it
import std.time

unsafe function Count( ) as Int64
	return std.time.leap_seconds( ).size( )
endfunction

unsafe function Main( ) as Int32
	const count = Count( )
	std.io.println( count )
	return 0
endfunction

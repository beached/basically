' EXPECT: error std is always there, so it is not imported.  These parts of it are: std.algorithm, std.bigint, std.bitset, std.calendar, std.channel, std.char8_view, std.hash_map, std.signal, std.task, std.time, std.time_zone
import std

function Main( args as String[] ) as Int32
	std.io.println( 1 )
	return 0
endfunction

' EXPECT: error std is always there, so it is not imported.  These parts of it are: std.algorithm, std.benchmark, std.bigint, std.binary, std.binary_bigint, std.binary_bitset, std.binary_time, std.bitset, std.calendar, std.channel, std.char8_view, std.fs, std.hash_map, std.json, std.json_bigint, std.json_bitset, std.json_date, std.json_time_zone, std.nullable, std.process, std.signal, std.sink, std.source, std.task, std.time, std.time_zone, std.tuple
import std

function Main( args as String[] ) as Int32
	std.io.println( 1 )
	return 0
endfunction

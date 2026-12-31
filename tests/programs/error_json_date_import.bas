' EXPECT: error import std.json_date
import std.json
import std.time

function Main( ) as Int32
	var time as std.time.SysSeconds
	std.io.println( std.json.to_string( time ) )
	return 0
endfunction

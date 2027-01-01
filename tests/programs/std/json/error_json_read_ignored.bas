' EXPECT: error an ignored member needs a std.json.default_value
import std.json

class T
	@std.json.ignored var x = 0
endclass

function Main( ) as Int32
	_ = std.json.from_json( T, "{}" )
	return 0
endfunction

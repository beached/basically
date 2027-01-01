' EXPECT: error a std.json.default_value of std.String is for a member of Int64
import std.json

class T
	@std.json.default_value( "1" ) var x = 0
endclass

function Main( ) as Int32
	_ = std.json.from_json( T, "{}" )
	return 0
endfunction

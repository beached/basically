' EXPECT: error write_enum_string is given Int64, which is not an enum
import std.json

function Main( ) as Int32
	var w = std.json.Writer( of String )( "" )
	w.write_enum_string( 1 )
	return 0
endfunction

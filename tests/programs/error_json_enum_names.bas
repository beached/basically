' EXPECT: error has two enumerators with the text
import std.json

@std.json.enum_string
enum Color
	red
	@std.json.name( "red" ) crimson
endenum

function Main( ) as Int32
	std.io.println( std.json.to_string( Color.red ) )
	return 0
endfunction

' EXPECT: error takes nothing in its
import std.json

class Three
	var a = 0
	var b = 0
	var c = 0
endclass

class Holder
	@std.json.map var items as Three[]
endclass

function Main( ) as Int32
	var h as Holder
	std.io.println( std.json.to_string( h ) )
	return 0
endfunction

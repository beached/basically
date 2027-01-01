' EXPECT: error Cannot change bytes while view all is active
import std.char8_view

function Main( _ as String[] ) as Int32
	var bytes = "hello" as Byte[]
	var all = std.Char8View( bytes )
	bytes.append( bytes[0] )
	std.io.println( all.size( ) )
	return 0
endfunction

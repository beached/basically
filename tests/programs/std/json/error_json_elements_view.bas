' EXPECT: error Cannot change data while view foreach group 1 is active
import std.json

function Main( )
	var data = { 91u8 as Byte, 49u8 as Byte, 93u8 as Byte }
	foreach n in std.json.Elements( of Int64 )( data.view( ) )
		data.append( 32u8 as Byte )
		std.io.println( "{}", n )
	next
endfunction

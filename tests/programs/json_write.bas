' EXPECT: exit 0
' OUTPUT: [[[1,-2],[3]],[5,null],"a\"b\\c\n\t héllo",true,1.5,1e+30,null,""]
' OUTPUT: ["ends\"","ends\n","\\","\u0001",""]
' std.json.Writer and the value classes write nested arrays, nullables, escaped
' text and numbers to bytes
import std.json

function Main( ) as Int32
	var w = std.json.Writer( of Byte[] )( Byte[0] )
	var grid = { { 1, -2 }, { 3 } }
	var maybe as Optional( of Int64 )[]
	maybe.append( Optional( of Int64 )( 5 ) )
	maybe.append( Optional( of Int64 )( ) )
	w.open_array( )
	w.write_value( grid, std.json.array( std.json.array( std.json.signed ) ) )
	w.write_value( maybe, std.json.array( std.json.nullable( std.json.signed ) ) )
	w.write_value( "a\"b\\c\n\t héllo", std.json.string )
	w.write_value( true, std.json.boolean )
	w.write_number( 1.5 )
	w.write_number( 1.0e30 )
	w.write_null( )
	w.write_string( "" )
	w.close_array( )
	std.io.println( std.try_decode_utf8( w.output.out ).value_or_throw( std.Utf8Error( ) ) )
	' The first and last bytes of a text are escaped as any other
	var edges = std.json.Writer( of String )( "" )
	edges.write_value( { "ends\"", "ends\n", "\\", "\u0001", "" }, std.json.array( std.json.string ) )
	std.io.println( edges.output.out )
	return 0
endfunction

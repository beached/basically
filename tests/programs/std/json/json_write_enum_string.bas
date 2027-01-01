' EXPECT: exit 0
' OUTPUT: ["green","dark green","large",2,"small"]
' OUTPUT: {"color":"red","size":"large"}
' std.json.Writer writes an enum as the text of its enumerator, whether or not
' the enum is declared that way
import std.json

enum Color as UInt8
	red
	green
	@std.json.name( "dark green" ) dark
endenum

@std.json.enum_string
enum Size
	small
	large
endenum

function Main( ) as Int32
	var w = std.json.Writer( of String )( "" )
	w.open_array( )
	w.write_enum_string( Color.green )
	w.write_enum_string_or_number( Color.dark )
	w.write_enum_string( Size.large )
	w.write_value( Color.dark )
	w.write_value( Size.small )
	w.close_array( )
	std.io.println( w.output.out )

	var members = std.json.Writer( of String )( "" )
	members.open_object( )
	members.add_key( "color" )
	members.write_enum_string( Color.red )
	members.add_key( "size" )
	members.write_enum_string_or_number( Size.large )
	members.close_object( )
	std.io.println( members.output.out )
	return 0
endfunction

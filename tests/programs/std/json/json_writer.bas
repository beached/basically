' EXPECT: exit 0
' OUTPUT: {"name":"Ada","list":[1,2,3,4],"empty":{},"last":null}
' OUTPUT: [{"a":[[]]}]
' OUTPUT: [1][2]
' OUTPUT: close_object without an object
' OUTPUT: A value in an object needs a key
' OUTPUT: add_key is for the next member of an object
' OUTPUT: close_object after a key with no value
' OUTPUT: write_array_values without an array
' OUTPUT: NaN and Infinity cannot be written as JSON
' OUTPUT: An earlier value could not be written
' OUTPUT: true
' OUTPUT: {"to":"standard output","open":[1,2]}
' Writing by hand: objects, arrays, and closing what is open at the end
import std.json

function scoped( )
	var w = std.json.Writer( of std.io.StandardStream )( std.io.out )
	w.open_object( )
	w.write_key_value( "to", "standard output" )
	w.add_key( "open" )
	w.open_array( )
	w.write_value( 1 )
	w.write_value( 2 )
endfunction

function Main( ) as Int32
	var w = std.json.Writer( of String )( "" )
	w.open_object( )
	w.write_key_value( "name", "Ada" )
	w.add_key( "list" )
	w.open_array( )
	w.write_array_values( { 1, 2, 3 } )
	w.write_value( 4 )
	w.close_array( )
	w.add_key( "empty" )
	w.open_object( )
	w.close_object( )
	w.add_key( "last" )
	w.finalize( )
	std.io.println( w.output.out )

	var deep = std.json.Writer( of String )( "" )
	deep.open_array( )
	deep.open_object( )
	deep.add_key( "a" )
	deep.open_array( )
	deep.open_array( )
	deep.finalize( )
	std.io.println( deep.output.out )

	var again = std.json.Writer( of String )( "" )
	again.open_array( )
	again.write_value( 1 )
	again.reset( )
	again.open_array( )
	again.write_value( 2 )
	again.finalize( )
	std.io.println( again.output.out )

	var bad = std.json.Writer( of String )( "" )
	bad.open_array( )
	try
		bad.close_object( )
	catch( e as std.json.Error )
		std.io.println( e.message )
	endtry
	bad.open_object( )
	try
		bad.write_value( 1 )
	catch( e as std.json.Error )
		std.io.println( e.message )
	endtry
	bad.add_key( "k" )
	try
		bad.add_key( "j" )
	catch( e as std.json.Error )
		std.io.println( e.message )
	endtry
	try
		bad.close_object( )
	catch( e as std.json.Error )
		std.io.println( e.message )
	endtry
	bad.write_value( 1 )
	try
		bad.write_array_values( { 1 } )
	catch( e as std.json.Error )
		std.io.println( e.message )
	endtry

	var broken = std.json.Writer( of String )( "" )
	broken.open_array( )
	broken.write_value( 1 )
	try
		broken.write_value( 0.0 / 0.0 )
	catch( e as std.json.Error )
		std.io.println( e.message )
	endtry
	try
		broken.write_value( 2 )
	catch( e as std.json.Error )
		std.io.println( e.message )
	endtry
	broken.finalize( )
	std.io.println( "{}", broken.output.out = "[1," )

	scoped( )
	std.io.println( )
	return 0
endfunction

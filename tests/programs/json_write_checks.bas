' EXPECT: exit 0
' OUTPUT: 2.5
' OUTPUT: NaN and Infinity cannot be written as JSON
' OUTPUT: NaN and Infinity cannot be written as JSON
' OUTPUT: ["ff",null]
' OUTPUT: JSON text holds one value
' OUTPUT: close_array without an array
' OUTPUT: {"x":1,"name":2}
' OUTPUT: ["héllo","x","né"] 18 n
' What JSON cannot hold, and calls of a Writer that would not make one value,
' throw.  Mappings of the program's own nest in the library's, and one for a
' class writes its keys, which are built when compiling, straight to an Output
import std.json

class Hex
	function kind( ) as std.json.Kind
		return std.json.Kind.string
	endfunction

	function write( of O )( out as O mutable, value as Int64 )
		out.write_string( std.format( "{:x}", value ) )
	endfunction
endclass

class Members
	function write( of O )( out as O mutable, readonly value )
		var first = True
		foreach m in std.refl.members( std.refl.typeof( value ) )
			const head = "{\"" + m.name + "\":"
			const rest = ",\"" + m.name + "\":"
			if first then
				out.first_member( head )
				first = False
			else
				out.member( rest )
			endif
			out.write_number( std.refl.member( value, m ) )
		next
		out.close( "}" )
	endfunction
endclass

class P
	var x = 1
	var name = 2
endclass

function attempt( value as Float64 )
	var w = std.json.Writer( of String )( "" )
	try
		w.write_value( value, std.json.signed )
		std.io.println( w.output.out )
	catch( e as std.json.Error )
		std.io.println( e.message )
	endtry
endfunction

function Main( _ as String[] ) as Int32
	var zero = 0.0
	attempt( 2.5 )
	attempt( 1.0 / zero )
	attempt( zero / zero )

	var w = std.json.Writer( of String )( "" )
	w.write_value( { Optional( of Int64 )( 255 ), Optional( of Int64 )( ) }, std.json.array( std.json.nullable( Hex( ) ) ) )
	std.io.println( w.output.out )
	try
		w.write_null( )
	catch( e as std.json.Error )
		std.io.println( e.message )
	endtry
	try
		w.close_array( )
	catch( e as std.json.Error )
		std.io.println( e.message )
	endtry

	var out = std.json.Output( of String )( "" )
	var p as P
	Members( ).write( out, p )
	std.io.println( out.out )

	' Text added to a String without being checked again still knows its Chars
	var text = std.json.Writer( of String )( "" )
	text.write_value( { "héllo", "x", "né" }, std.json.array( std.json.string ) )
	var result = text.output.out
	std.io.dumpln( " ", result, result.size( ), result[14] )
	return 0
endfunction

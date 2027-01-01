' EXPECT: exit 0
' OUTPUT: ok
' OUTPUT: ok
' OUTPUT: ok
' The pretty forms put each element and member on a line of its own, and an
' empty array stays on one
import std.json

class Members
	function write( of O )( out as O mutable, readonly value )
		var first = true
		foreach m in std.refl.members( std.refl.typeof( value ) )
			const head = "{\"" + m.name + "\":"
			const rest = ",\"" + m.name + "\":"
			if first then
				out.first_member( head )
				first = false
			else
				out.member( rest )
			endif
			out.write_number( std.refl.member( value, m ) )
		next
		out.close( "}" )
	endfunction
endclass

' A style of the program's own
class Tabs
	const newline = "\n"
	const indent = "\t"
	const indent_size = 1
	const space = ""
endclass

class P
	var x = 1
	var name = 2
endclass

function check( readonly text as String, readonly expected as String )
	if text = expected then
		std.io.println( "ok" )
	else
		std.io.println( text )
	endif
endfunction

function Main( _ as String[] ) as Int32
	var grid = Int64[][0]
	grid.append( { 1, 2 } )
	grid.append( Int64[0] )

	var w = std.json.PrettyWriter( of String )( "" )
	w.open_array( )
	w.write_value( grid, std.json.array( std.json.array( std.json.signed ) ) )
	w.write_null( )
	w.open_array( )
	w.close_array( )
	w.close_array( )
	check( w.output.out, "[\n  [\n    [\n      1,\n      2\n    ],\n    []\n  ],\n  null,\n  []\n]" )

	var tabbed = std.json.BasicOutput( of String, Tabs )( "" )
	std.json.array( std.json.signed ).write( tabbed, { 7 } )
	check( tabbed.out, "[\n\t7\n]" )

	var out = std.json.PrettyOutput( of String )( "" )
	var p as P
	Members( ).write( out, p )
	check( out.out, "{\n  \"x\": 1,\n  \"name\": 2\n}" )
	return 0
endfunction

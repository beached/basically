' EXPECT: exit 0
' OUTPUT: {"a \"name\"":"square","corners":[{"x":1,"y":2},{"x":1,"y":2}],"parent":null,"filled":true,"scale":1.5,"grid":[0,0]}
' OUTPUT: "n"{"x":1,"y":2}
' OUTPUT: {}
' OUTPUT: {"value":0,"children":[{"value":0,"children":[]}]}
' OUTPUT: {"user":"ann"}{"total":3}{"kind":"key"}
' OUTPUT: {"size":{"height":4,"w":3},"lid":{"height":4},"spares":[{"height":4}]}
' OUTPUT: {"height":4}
' OUTPUT: true
' OUTPUT: 19
' Values written with the mappings worked out from their types: classes, the
' annotations on their members, private members, blocks and alternatives
import std.json

class Point
	var x = 1
	var y = 2
endclass

class Shape
	@std.json.name( "a \"name\"" ) var label = "square"
	var corners as Point[]
	@std.json.ignored var scratch = 7
	var note as Optional( of String )
	@std.json.write_null var parent as Optional( of Point )
	var filled = True
	var scale = 1.5
	var grid as Int64[const 2]
endclass

class Nothing
endclass

class Node
	var value = 0
	var children as Node[]
endclass

@std.json.reflect
class Account
	var user = "ann"
	private var password = "secret"
endclass

@std.json.reflect_all
class Counter
	private var total = 3
endclass

class Token
	private var id = 9
	@std.json.name( "kind" ) var type = "key"
endclass

' A class that cannot be changed, mapped by a block
class Size
	private var width = 3
	var height = 4
	var unit = "cm"
endclass

customize std.json.Mapping( of Size )
	member height
	@std.json.name( "w" ) member width
endcustomize

customize std.json.Mapping( of Size ) as Tall
	member height
endcustomize

class Box
	var size as Size
	@std.json.use( of Tall )( ) var lid as Size
	@std.json.use( of Tall )( ) var spares as Size[]
endclass

function Main( ) as Int32
	var shape as Shape
	shape.corners.append( Point( ) )
	shape.corners.append( Point( ) )
	std.io.println( std.json.to_string( shape ) )
	shape.note = Optional( of String )( "n" )
	shape.parent = Optional( of Point )( Point( ) )
	std.io.println( std.json.to_string( shape.note ) + std.json.to_string( shape.parent ) )
	var nothing as Nothing
	std.io.println( std.json.to_string( nothing ) )
	var tree as Node
	tree.children.append( Node( ) )
	std.io.println( std.json.to_string( tree ) )
	var account as Account
	var counter as Counter
	var token as Token
	std.io.println( std.json.to_string( account ) + std.json.to_string( counter ) + std.json.to_string( token ) )
	var box as Box
	box.spares.append( Size( ) )
	std.io.println( std.json.to_string( box ) )
	var size as Size
	std.io.println( std.json.to_string( size, Tall ) )

	var w = std.json.PrettyWriter( of String )( "" )
	w.write_value( { Point( ) } )
	std.io.println( w.output.out = "[\n  {\n    \"x\": 1,\n    \"y\": 2\n  }\n]" )

	var bytes = Byte[0]
	std.json.write( bytes, size )
	std.json.write( bytes, 5 )
	std.io.println( bytes.size( ) )
	return 0
endfunction

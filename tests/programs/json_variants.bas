' EXPECT: exit 0
' OUTPUT: [2.5,"a",true,null,[1,2],{"x":1,"y":2}]
' OUTPUT: true
' OUTPUT: [{"type":"Circle","x":1,"y":2},{"type":"None"}]
' OUTPUT: true
' OUTPUT: true
' OUTPUT: true
' OUTPUT: {"kind":"Number","held":5,"more":{"kind":"None","held":null}}
' OUTPUT: true
' OUTPUT: true
' OUTPUT: 0 unknown_alternative
' OUTPUT: 0 missing_member
' OUTPUT: 0 unknown_alternative
' OUTPUT: 18 unknown_alternative
' OUTPUT: 0 missing_member
' The four layouts of a variant
import std.json

class Point
	var x = 0
	var y = 0
endclass

variant Any
	Number as Float64
	Text as String
	Flag as Boolean
	Nothing
	List as Int64[]
	At as Point
endvariant

variant Shape
	Circle as Point
	None
endvariant

variant Item
	Point as Point
	@std.json.name( "a number" )
	Count as Int64
	None
endvariant

variant Small
	Number as Int64
	None
endvariant

variant Shapeless
	Number as Int64
	Text as String
endvariant

@std.json.untagged
customize std.json.Mapping( of Shapeless )
endcustomize

@std.json.untagged
customize std.json.Mapping( of Any )
endcustomize

@std.json.intrusive( "type" )
customize std.json.Mapping( of Shape )
endcustomize

class Items
	@std.json.wrapped( "type", "value" ) var items as Item[]
endclass

@std.json.strict
class Holder
	@std.json.tagged( "kind" ) var held = Small.None
endclass

class Outer
	@std.json.tagged( "kind" ) var held = Small.None
	var more as Holder
endclass

function check( T as Type const, readonly text )
	try
		_ = std.json.parse( T, text )
		std.io.println( "read" )
	catch( e as std.json.ParseError )
		std.io.println( "{} {}", e.offset, e.reason )
	endtry
endfunction

function Main( ) as Int32
	var text = "[2.5,\"a\",true,null,[1,2],{\"x\":1,\"y\":2}]"
	var any = std.json.parse( Any[], text )
	var written = std.json.to_string( any )
	std.io.println( written )
	std.io.println( "{}", written = text )

	var shapes = std.json.parse( Shape[], "[{\"y\":2,\"x\":1,\"type\":\"Circle\"},{\"type\":\"None\",\"extra\":1}]" )
	var shape_text = std.json.to_string( shapes )
	std.io.println( shape_text )
	std.io.println( "{}", std.json.to_string( std.json.parse( Shape[], shape_text ) ) = shape_text )
	var pretty = std.json.PrettyWriter( of String )( "" )
	pretty.write_value( shapes )
	pretty.finalize( )
	std.io.println( "{}", std.json.to_string( std.json.parse( Shape[], pretty.output.out ) ) = shape_text )

	var items = std.json.parse( Items, "{\"items\":[{\"value\":{\"x\":1,\"y\":2},\"type\":\"Point\"},{\"type\":\"a number\",\"value\":5},{\"type\":\"None\"}]}" )
	var items_text = std.json.to_string( items )
	std.io.println( "{}", items_text = "{\"items\":[{\"type\":\"Point\",\"value\":{\"x\":1,\"y\":2}},{\"type\":\"a number\",\"value\":5},{\"type\":\"None\"}]}" )

	var outer = std.json.parse( Outer, "{\"held\":5,\"more\":{\"held\":null,\"kind\":\"None\"},\"kind\":\"Number\"}" )
	var outer_text = std.json.to_string( outer )
	std.io.println( outer_text )
	std.io.println( "{}", std.json.to_string( std.json.parse( Outer, outer_text ) ) = outer_text )
	std.io.println( "{}", std.json.parse( Holder, "{\"kind\":\"Number\",\"held\":7}" ).held is Small.Number )

	check( Shape, "{\"type\":\"Square\"}" )
	check( Shape, "{\"x\":1}" )
	check( Shapeless, "true" )
	check( Items, "{\"items\":[{\"type\":\"Nope\"}]}" )
	check( Holder, "{\"held\":1}" )
	return 0
endfunction

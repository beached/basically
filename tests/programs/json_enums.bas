' EXPECT: exit 0
' OUTPUT: 2
' OUTPUT: true
' OUTPUT: {"plain":1,"named":"green","either":"dark green","many":["red","green"],"maybe":"red","declared":"large"}
' OUTPUT: green red green dark red large
' OUTPUT: green
' OUTPUT: 0 unknown_enumerator
' OUTPUT: 0 unknown_enumerator
' OUTPUT: 0 number_out_of_range
' OUTPUT: 0 unexpected_token
' OUTPUT: 19 unknown_enumerator
' Enums, as numbers and as the names of their enumerators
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

class Paint
	var plain = Color.green
	@std.json.enum_string var named = Color.green
	@std.json.enum_string_or_number var either = Color.dark
	@std.json.enum_string var many as Color[]
	@std.json.enum_string var maybe as Optional( of Color )
	var declared = Size.large
endclass

function check( T as Type const, readonly text )
	try
		_ = std.json.from_json( T, text )
		std.io.println( "read {}", std.refl.typename( T ) )
	catch( e as std.json.ParseError )
		std.io.println( "{} {}", e.offset, e.reason )
	endtry
endfunction

function Main( ) as Int32
	std.io.println( std.json.to_json( Color.dark ) )
	std.io.println( std.json.to_json( { Color.dark } ) = "[2]" )

	var paint as Paint
	paint.many.append( Color.red )
	paint.many.append( Color.green )
	paint.maybe = Optional( of Color )( Color.red )
	var text = std.json.to_json( paint )
	std.io.println( text )

	var back = std.json.from_json( Paint, "{\"plain\":1,\"named\":\"red\",\"either\":1,\"many\":[\"dark green\",\"red\"],\"maybe\":\"red\",\"declared\":\"large\"}" )
	std.io.println( "{} {} {} {} {} {}", back.plain, back.named, back.either, back.many[0], back.maybe.value( ), back.declared )
	std.io.println( std.json.from_json( Paint, text ).named )

	check( Color, "3" )
	check( Size, "\"medium\"" )
	check( Color, "256" )
	check( Color, "\"red\"" )
	check( Paint, "{\"plain\":1,\"named\":\"blue\"}" )
	return 0
endfunction

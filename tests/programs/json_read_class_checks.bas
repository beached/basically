' EXPECT: exit 0
' OUTPUT: 7 missing_member
' OUTPUT: 2 missing_member
' OUTPUT: read Point
' OUTPUT: read Point
' OUTPUT: read Point
' OUTPUT: 11 unexpected_token
' OUTPUT: 12 unexpected_end
' OUTPUT: 7 unexpected_token
' OUTPUT: 5 unexpected_token
' OUTPUT: 1 unexpected_token
' OUTPUT: 13 unexpected_token
' OUTPUT: 0 unexpected_token
' OUTPUT: 18 unexpected_token
' OUTPUT: 8 unexpected_token
' OUTPUT: 12 unexpected_token
' OUTPUT: 8 unexpected_token
' OUTPUT: 8 invalid_string
' OUTPUT: 7 invalid_number
' OUTPUT: read Point
' OUTPUT: 516 too_deep
' OUTPUT: 3840 too_deep
' Objects that are not JSON, or do not fit the class, throw a std.json.ParseError
import std.json

class Point
	var x as Int64
	var y as Int64
endclass

class Node
	var next_nodes as Node[]
endclass

function check( T as Type const, readonly text as String )
	try
		_ = std.json.from_json( T, text )
		std.io.println( "read {}", std.refl.typename( T ) )
	catch( e as std.json.ParseError )
		std.io.println( "{} {}", e.offset, e.reason )
	endtry
endfunction

function nested( count as Int64 ) as String
	var text = ""
	for _ = 0 to count
		text = text + "["
	next
	for _ = 0 to count
		text = text + "]"
	next
	return text
endfunction

function Main( ) as Int32
	check( Point, "{\"x\":1}" )
	check( Point, "{}" )
	check( Point, "{\"x\":1,\"x\":2,\"y\":3}" )
	check( Point, "{\"y\":1,\"y\":2,\"x\":3}" )
	check( Point, "{\"x\":1,\"y\":2,\"x\":3}" )
	check( Point, "{\"x\":1,\"y\":null}" )
	check( Point, "{\"x\":1,\"y\":2" )
	check( Point, "{\"x\":1 \"y\":2}" )
	check( Point, "{\"x\" 1,\"y\":2}" )
	check( Point, "{x:1,\"y\":2}" )
	check( Point, "{\"x\":1,\"y\":2,}" )
	check( Point, "[1,2]" )
	' What is passed over is checked too, whether before or after what is wanted
	check( Point, "{\"x\":1,\"y\":2,\"z\":01}" )
	check( Point, "{\"z\":[1,],\"x\":1,\"y\":2}" )
	check( Point, "{\"z\":{\"a\":1,},\"x\":1,\"y\":2}" )
	check( Point, "{\"z\":nul,\"x\":1,\"y\":2}" )
	check( Point, "{\"z\":\"\\q\",\"x\":1,\"y\":2}" )
	check( Point, "{\"z\":1.,\"x\":1,\"y\":2}" )
	' Depth is limited, for what is passed over and for a class that holds itself
	check( Point, "{\"z\":" + nested( 511 ) + ",\"x\":1,\"y\":2}" )
	check( Point, "{\"z\":" + nested( 512 ) + ",\"x\":1,\"y\":2}" )
	var deep = ""
	for _ = 0 to 1000
		deep = deep + "{\"next_nodes\":["
	next
	check( Node, deep )
	return 0
endfunction

' EXPECT: exit 0
' OUTPUT: 3 true true true
' OUTPUT: true
' OUTPUT: [["x"]] 1
' OUTPUT: {"kind":["only"]} {"kind":{"a":1}}
' OUTPUT: 1 unexpected_token
' A std.HashSet is an array of its elements, in no order
import std.hash_map
import std.json

class Holder
	var names as std.HashSet( of String )
endclass

class Pick
	@std.json.untagged var kind as Either
endclass

variant Either
	Names as std.HashSet( of String )
	Counts as std.HashMap( of String, Int64 )
endvariant

function Main( ) as Int32
	var holder = std.json.parse( Holder, "{\"names\":[\"a\",\"b\",\"a\",\"c\"]}" )
	std.io.println( "{} {} {} {}", holder.names.size( ), holder.names.contains( "a" ), holder.names.contains( "b" ), holder.names.contains( "c" ) )
	var again = std.json.parse( Holder, std.json.to_string( holder ) )
	std.io.println( "{}", again.names = holder.names )

	var one = std.json.parse( std.HashSet( of String )[], "[[\"x\"]]" )
	std.io.println( "{} {}", std.json.to_string( one ), one.size( ) )

	var set = std.json.to_string( std.json.parse( Pick, "{\"kind\":[\"only\"]}" ) )
	var map = std.json.to_string( std.json.parse( Pick, "{\"kind\":{\"a\":1}}" ) )
	std.io.println( "{} {}", set, map )
	try
		_ = std.json.parse( std.HashSet( of Int64 ), "{}" )
		std.io.println( "read" )
	catch( e as std.json.ParseError )
		std.io.println( "1 {}", e.reason )
	endtry
	return 0
endfunction

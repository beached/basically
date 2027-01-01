' EXPECT: exit 0
' OUTPUT: [[1,2,3],[4,5,6]] 2 3
' OUTPUT: [[[[1],[2]]],[[[3],[4]]]]
' OUTPUT: [[[1,2],[3,4]]]
' OUTPUT: [[],[]] 2 0
' OUTPUT: [] 0 0
' OUTPUT: 10 wrong_size
' OUTPUT: 12 wrong_size
' OUTPUT: 1 unexpected_token
' OUTPUT: 0 wrong_size
' OUTPUT: [[[[[1,2,3]],[[4,5,6]]],[[[7,8,9]],[[10,11,12]]]]] true
' OUTPUT: [[[],[]],[[],[]]] 2 2 0
' OUTPUT: [[{"name":"a"}],[{"name":"b"}]] b
' An array with more than one size is arrays of arrays
import std.json

class Named
	var name as String
endclass

function check( T as Type const, readonly text )
	try
		_ = std.json.from_json( T, text )
		std.io.println( "read" )
	catch( e as std.json.ParseError )
		std.io.println( "{} {}", e.offset, e.reason )
	endtry
endfunction

function Main( ) as Int32
	var grid = std.json.from_json( Int64[,], "[[1,2,3],[4,5,6]]" )
	std.io.println( "{} {} {}", std.json.to_json( grid ), grid.size( 0 ), grid.size( 1 ) )
	std.io.println( std.json.to_json( std.json.from_json( Int64[,,,], "[[[[1],[2]]],[[[3],[4]]]]" ) ) )
	std.io.println( std.json.to_json( std.json.from_json( Int64[const 1, 2, 2], "[[[1,2],[3,4]]]" ) ) )
	var empty = std.json.from_json( Int64[,], "[[],[]]" )
	std.io.println( "{} {} {}", std.json.to_json( empty ), empty.size( 0 ), empty.size( 1 ) )
	var none = std.json.from_json( Int64[,], "[]" )
	std.io.println( "{} {} {}", std.json.to_json( none ), none.size( 0 ), none.size( 1 ) )
	check( Int64[,], "[[1,2],[3]]" )
	check( Int64[,], "[[1,2],[3,4,5]]" )
	check( Int64[,], "[1,2]" )
	check( Int64[const 2, 2], "[[1,2]]" )
	var text = "[[[[[1,2,3]],[[4,5,6]]],[[[7,8,9]],[[10,11,12]]]]]"
	var five = std.json.from_json( Int64[,,,,], text )
	std.io.println( "{} {}", std.json.to_json( five ), std.json.to_json( five ) = text )
	var hollow = std.json.from_json( Int64[,,], "[[[],[]],[[],[]]]" )
	std.io.println( "{} {} {} {}", std.json.to_json( hollow ), hollow.size( 0 ), hollow.size( 1 ), hollow.size( 2 ) )
	var names = std.json.from_json( Named[,], "[[{\"name\":\"a\"}],[{\"name\":\"b\"}]]" )
	std.io.println( "{} {}", std.json.to_json( names ), names[1, 0].name )
	return 0
endfunction

' EXPECT: exit 0
' OUTPUT: {"headers":{"a":"1","b":"2","a":"3"},"named":{"x":1,"x":2},"tags":{"t":[1,2]}}
' OUTPUT: true 3
' OUTPUT: {"scores":[{"name":"bo","score":9}]}
' OUTPUT: bo 9
' OUTPUT: {"by_list":[{"key":[1,2],"value":true}]}
' OUTPUT: true
' OUTPUT: 2 c
' OUTPUT: [[1,"a"],[1,"b"]]
' OUTPUT: 2 1
' OUTPUT: 11 missing_member
' OUTPUT: 11 wrong_size
' OUTPUT: 15 wrong_size
' Keys and values as an object, as entries and as pairs
import std.hash_map
import std.json
import std.tuple

class HeaderName
	var text as String

	function HeaderName( )
	endfunction

	function HeaderName( readonly text as String )
		self.text = text
	endfunction

	operator as String
		return text
	endoperator
endclass

class Header
	var name as HeaderName
	var value as Int64

	function Header( )
	endfunction

	function Header( readonly name as HeaderName, value as Int64 )
		self.name = name
		self.value = value
	endfunction
endclass

class Request
	@std.json.map var headers as std.Tuple( of String, String )[]
	@std.json.map var named as Header[]
	@std.json.map var tags as std.HashMap( of String, Int64[] )
endclass

class Board
	@std.json.entries( "name", "score" ) var scores as std.HashMap( of String, Int64 )
endclass

class Lists
	@std.json.entries var by_list as std.Tuple( of Int64[], Boolean )[]
endclass

class Numbers
	@std.json.pairs var names as std.HashMap( of Int64, String )
	@std.json.pairs var all as std.Tuple( of Int64, String )[]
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
	var text = "{\"headers\":{\"a\":\"1\",\"b\":\"2\",\"a\":\"3\"},\"named\":{\"x\":1,\"x\":2},\"tags\":{\"t\":[1,2]}}"
	var request = std.json.from_json( Request, text )
	var written = std.json.to_json( request )
	std.io.println( written )
	std.io.println( "{} {}", written = text, request.headers.size( ) )

	var board = std.json.from_json( Board, "{\"scores\":[{\"score\":5,\"other\":[],\"name\":\"bo\"},{\"name\":\"bo\",\"score\":9}]}" )
	std.io.println( std.json.to_json( board ) )
	std.io.println( "bo {}", board.scores["bo"] )

	var lists_text = "{\"by_list\":[{\"key\":[1,2],\"value\":true}]}"
	var lists = std.json.from_json( Lists, lists_text )
	var lists_written = std.json.to_json( lists )
	std.io.println( lists_written )
	std.io.println( "{}", lists_written = lists_text )

	var numbers = std.json.from_json( Numbers, "{\"names\":[[7,\"a\"],[8,\"b\"],[7,\"c\"]],\"all\":[[1,\"a\"],[1,\"b\"]]}" )
	std.io.println( "{} {}", numbers.names.size( ), numbers.names[7] )
	std.io.println( std.json.to_json( numbers.all ) )
	std.io.println( "{} {}", numbers.all.size( ), numbers.all[0][0] )

	check( Board, "{\"scores\":[{\"name\":\"a\"}]}" )
	check( Numbers, "{\"all\":[[1]],\"names\":[]}" )
	check( Numbers, "{\"all\":[[1,\"a\",2]],\"names\":[]}" )
	return 0
endfunction

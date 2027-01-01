' EXPECT: exit 0
' OUTPUT: done
' A key may have space between its closing quote and the colon, whether it is
' the member expected, one found by looking further, or one the class is without
import std.json

class Point
	var x = 0
	var name = ""
	var names = ""
endclass

function Check( readonly json as String )
	var point = std.json.from_json( Point, json )
	if point.x <> 1 or point.name <> "a" or point.names <> "b" then
		std.io.println( "failed: {} gave {} {} {}", json, point.x, point.name, point.names )
	endif
endfunction

function Fails( readonly json as String )
	try
		_ = std.json.from_json( Point, json )
		std.io.println( "failed: {} was read", json )
	catch( e as std.json.ParseError )
		_ = e
	endtry
endfunction

function Main( ) as Int32
	' In order
	Check( R"({"x" :1,"name" : "a","names"   :"b"})" )
	Check( "{\"x\"\t:1,\"name\"\r\n:\"a\",\"names\" \n :\"b\"}" )
	' Out of order, with keys the class is without, one of them a longer name
	Check( R"({"names" :"b","other" : [1,2],"x" :1,"nameless" :0,"name" :"a"})" )
	Check( R"({"nam" :9,"name" :"a","x"          :1,"names" :"b"})" )

	' What is between the quote and the colon has to be space
	Fails( R"({"x" y:1,"name":"a","names":"b"})" )
	Fails( R"({"x"y :1,"name":"a","names":"b"})" )
	Fails( R"({"x":1,"name" "a":"a","names":"b"})" )
	Fails( R"({"x":1,"other" y:0,"name":"a","names":"b"})" )

	std.io.println( "done" )
	return 0
endfunction

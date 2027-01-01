' EXPECT: exit 0
' OUTPUT: 1 3
' OUTPUT: 1 3
' OUTPUT: 1 3
' The first of a key is the one used, and the rest are passed over
import std.json

class Point
	var x = 0
	var y = 0
endclass

function show( readonly text as String )
	var point = std.json.from_json( Point, text )
	std.io.println( "{} {}", point.x, point.y )
endfunction

function Main( ) as Int32
	show( "{\"x\":1,\"x\":2,\"y\":3}" )
	show( "{\"y\":3,\"y\":4,\"x\":1}" )
	show( "{\"x\":1,\"y\":3,\"x\":\"not a number\"}" )
	return 0
endfunction

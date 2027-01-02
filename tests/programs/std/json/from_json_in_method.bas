' EXPECT: exit 0
' OUTPUT: a 2
' Reading a class inside a method.  Working out a constant of the library then
' used to check the method itself again, which failed
import std.json

class Params
	var uri = ""
	var count = 0
endclass

class Server
	var params as Params

	function receive( readonly text as String )
		params = std.json.from_json( Params, text )
	endfunction
endclass

function Main( ) as Int32
	var server as Server
	server.receive( "{\"uri\":\"a\",\"count\":2}" )
	std.io.dumpln( " ", server.params.uri, server.params.count )
	return 0
endfunction

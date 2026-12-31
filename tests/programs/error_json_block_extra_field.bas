' EXPECT: error has the public field total, which is not in the JSON; make it private
import std.json

class A
	var x = 0
endclass

customize std.json.Mapping( of A )
	var total as Int64
	member x
endcustomize

function Main( ) as Int32
	var a as A
	std.io.println( std.json.to_string( a ) )
	return 0
endfunction

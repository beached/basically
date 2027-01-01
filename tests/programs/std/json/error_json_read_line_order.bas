' EXPECT: error without a construct, its block's lines must name every member, in the order the class has them
import std.json

class T
	var x = 0
	var y = 0
endclass

customize std.json.Mapping( of T )
	member y
	member x
endcustomize

function Main( ) as Int32
	_ = std.json.from_json( T, "{}" )
	return 0
endfunction

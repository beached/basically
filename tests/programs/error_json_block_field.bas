' EXPECT: error VAR x declares a new field on the block for A, and leaves the member x alone
import std.json

class A
	var x = 0
endclass

customize std.json.Mapping( of A )
	@std.json.quoted
	var x as Int64
endcustomize

function Main( ) as Int32
	var a as A
	std.io.println( std.json.to_string( a ) )
	return 0
endfunction

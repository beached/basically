' EXPECT: error std.json cannot read a std.View
import std.json

function Main( ) as Int32
	var a = { 1 }
	_ = std.json.from_json( std.refl.typeof( a.view( ) ), "[1]" )
	return 0
endfunction

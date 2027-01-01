' EXPECT: error as Number has no parse
import std.json

class Box
	var x = 1
endclass

class Number
	function write( of O, C )( out as O mutable, readonly box, values as C )
		values.write( out, box.x )
	endfunction
endclass

const number = Number( )

@number
customize std.json.Mapping( of Box )
endcustomize

function Main( ) as Int32
	_ = std.json.from_json( Box, "1" )
	return 0
endfunction

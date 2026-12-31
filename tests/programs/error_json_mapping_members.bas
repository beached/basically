' EXPECT: error so doubled would not be used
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
	function doubled( readonly box as Box ) as Int64
		return box.x * 2
	endfunction
endcustomize

function Main( ) as Int32
	std.io.println( std.json.to_string( Box( ) ) )
	return 0
endfunction

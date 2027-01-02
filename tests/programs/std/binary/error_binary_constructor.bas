' EXPECT: error C declares a constructor
import std.binary

class C
	var x = 0

	function C( )
	endfunction
endclass

function Main( ) as Int32
	_ = std.binary.encode( C( ) )
	return 0
endfunction

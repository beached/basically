' EXPECT: error D has a destructor
import std.binary

class D
	var fd = 0

	function ~D( )
	endfunction
endclass

function Main( ) as Int32
	_ = std.binary.encode( D( ) )
	return 0
endfunction

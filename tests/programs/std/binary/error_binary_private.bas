' EXPECT: error C has private members
import std.binary

class C
	private var x = 0
endclass

function Main( ) as Int32
	_ = std.binary.encode( C( ) )
	return 0
endfunction

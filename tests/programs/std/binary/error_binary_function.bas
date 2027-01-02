' EXPECT: error a std.Function holds code of this program
import std.binary

class C
	var f as std.Function( of function( ) as Int64 )
endclass

function Main( ) as Int32
	_ = std.binary.encode( C( ) )
	return 0
endfunction

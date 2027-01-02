' EXPECT: error block is empty, which says not to
import std.binary

class C
	var x = 0
endclass

customize std.Binary( of C )
endcustomize

function Main( ) as Int32
	_ = std.binary.encode( C( ) )
	return 0
endfunction

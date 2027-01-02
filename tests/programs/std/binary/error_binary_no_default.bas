' EXPECT: error none that takes no arguments
import std.binary

class C
	private var n = 0

	function C( n as Int64 )
		self.n = n
	endfunction

	invariant( n >= 0 )
endclass

customize std.Binary( of C )
	const allow_private = true
endcustomize

function Main( ) as Int32
	_ = std.binary.encode( C( 1 ) )
	return 0
endfunction

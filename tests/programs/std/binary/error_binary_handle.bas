' EXPECT: error its member c: its member h: a Handle
import std.binary

class C
	private var h as Handle
endclass

customize std.Binary( of C )
	const allow_private = true
endcustomize

class D
	var c as C
endclass

function Main( ) as Int32
	_ = std.binary.encode( D( ) )
	return 0
endfunction

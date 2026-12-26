' EXPECT: error Cannot access x while mutable view mv is active
import std.bitset

function Main( ) as Int32
	var x = 42u
	var mv = std.MutableBitView( x )
	std.io.println( "{}", x )
	mv.set( 0 )
	return 0
endfunction

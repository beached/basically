' EXPECT: error Cannot make a MutableBitView from a read-only view
import std.bitset

function Main( ) as Int32
	var x = 42u
	var bv = std.BitView( x )
	var mv = std.MutableBitView( bv )
	std.io.println( "{}", mv.size( ) )
	return 0
endfunction

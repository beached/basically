' EXPECT: trap
import std.bitset

function Main( args as String[] ) as Int32
	var b as std.Bitset( of UInt8 )
	b.set_field( 1, 2, 4 )
	return 0
endfunction

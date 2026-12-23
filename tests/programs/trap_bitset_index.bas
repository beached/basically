' EXPECT: trap
import std.bitset

function Main( args as String[] ) as Int32
	var b as std.Bitset( of UInt8 )
	b[8] = true
	return 0
endfunction

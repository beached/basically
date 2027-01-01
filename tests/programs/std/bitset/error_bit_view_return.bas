' EXPECT: error
import std.bitset

function Bad( x as UInt64 ) as std.BitView
	return std.BitView( x )
endfunction

function Main( ) as Int32
	return 0
endfunction

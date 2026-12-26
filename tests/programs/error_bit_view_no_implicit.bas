' EXPECT: error
import std.bitset

function Take( v as std.BitView ) as Int64
	return v.size( )
endfunction

function Main( ) as Int32
	var bs = std.DynamicBitset( 8, true )
	' Must fail: no implicit conversion from DynamicBitset to BitView
	std.io.println( "{}", Take( bs ) )
	return 0
endfunction

' EXPECT: error std.algorithm.erase_if
' erase_if cannot shrink a fixed array
import std.algorithm

function Main( ) as Int32
	var a = { 1, 2, 3, 4 } as Int64[const 4]
	std.algorithm.erase_if( a, function( x as Int64 ) ( x % 2 = 0 ) )
	return 0
endfunction

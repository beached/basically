' EXPECT: trap
' MESSAGE: zero has 0 bits without end
import std.bigint

function Main( )
	std.io.println( std.BigInt( ).count_trailing_zeros( ) )
endfunction

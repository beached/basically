' EXPECT: trap
' MESSAGE: a negative BigInt has 1 bits without end
import std.bigint

function Main( )
	std.io.println( std.BigInt( -1 ).count_ones( ) )
endfunction

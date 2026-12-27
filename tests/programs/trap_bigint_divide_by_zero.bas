' EXPECT: trap
' MESSAGE: division by zero
import std.bigint

function Main( )
	std.io.println( std.BigInt( 1 ) % std.BigInt( 0 ) )
endfunction

' EXPECT: trap
' MESSAGE: negative shift count
import std.bigint

function Main( )
	std.io.println( std.BigInt( 1 ) << -1 )
endfunction

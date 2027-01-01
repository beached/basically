' EXPECT: trap
' MESSAGE: the BigInt does not fit in an Int32
import std.bigint

function Main( )
	var n = std.BigInt( Int32.Max ) + 1
	std.io.println( n as Int32 )
endfunction

' EXPECT: error not a std.Function
import std.process
import std.task

function Twice( n as Int64 ) as Int64
	return n * 2
endfunction

unsafe function Main( ) as Int32
	var f = std.Function( of function( Int64 ) as Int64 )( Twice )
	_ = std.process.isolate( f, 1 )
	return 0
endfunction

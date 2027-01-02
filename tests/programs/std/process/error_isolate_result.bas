' EXPECT: error needs a function with a result
import std.process
import std.task

function Say( n as Int64 )
	std.io.println( n )
endfunction

unsafe function Main( ) as Int32
	_ = std.process.isolate( Say, 1 )
	return 0
endfunction

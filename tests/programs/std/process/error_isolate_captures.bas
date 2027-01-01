' EXPECT: error std.process.isolate needs a function, or a lambda with no captures
import std.process
import std.task

unsafe function Main( ) as Int32
	var extra = 2
	_ = std.process.isolate( function( value as Int64 ) value + extra, 1 )
	return 0
endfunction

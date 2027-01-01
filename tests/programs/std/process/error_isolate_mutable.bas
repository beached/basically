' EXPECT: error mutable
import std.process
import std.task

function Change( value as Int64 mutable ) as Int64
	value += 1
	return value
endfunction

unsafe function Main( ) as Int32
	var n = 1
	_ = std.process.isolate( Change, n )
	return 0
endfunction

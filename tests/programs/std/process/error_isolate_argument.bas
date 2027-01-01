' EXPECT: error a Handle refers to something that only this program has
import std.process
import std.task

function Use( value as Handle ) as Int64
	return 1
endfunction

unsafe function Main( ) as Int32
	var none as Handle
	_ = std.process.isolate( Use, none )
	return 0
endfunction

' EXPECT: error the target does not have this signal
' A constant signal that the target does not have is found while compiling
import std.signal

function Main( ) as Int32
	var signals = std.signal.watch( std.signal.Signal.console_break )
	return 0
endfunction

' EXPECT: error the target does not have this signal
' A list of constant signals is checked too
import std.signal

function Main( ) as Int32
	var signals = std.signal.watch( { std.signal.Signal.interrupt, std.signal.Signal.console_break } )
	return 0
endfunction

' EXPECT: trap
' MESSAGE: the target does not have this signal
' A signal only known when running is checked then, and a WHEN leaves out what
' the target does not have
import std.signal

function Main( args as String[] ) as Int32
	when std.signal.is_supported( std.signal.Signal.console_break ) then
		var never = std.signal.watch( std.signal.Signal.console_break )
		_ = never
	endwhen
	var signal = std.signal.Signal.console_break
	if args.size( ) > 100 then
		signal = std.signal.Signal.interrupt
	endif
	var signals = std.signal.watch( signal )
	_ = signals
	return 0
endfunction

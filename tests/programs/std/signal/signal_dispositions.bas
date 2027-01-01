' EXPECT: exit 0
' NATIVE ONLY
' FLAGS: --allow-reserved
' OUTPUT: conflict
' OUTPUT: rolled back true
' OUTPUT: ignored true
' OUTPUT: overridden true
' OUTPUT: ignored again true
' OUTPUT: restored true
' Ignored signals stay ignored, handlers of other code are left, and what a
' signal did before is restored
import std.signal
import std.task
import std.time

' SIGUSR1 is 10 and SIGUSR2 is 12 on Linux, 30 and 31 on macOS
declare function set_handler lib "c" alias "signal" ( number as Int32, handler as cfunction( number as Int32 ) ) as Handle
declare function put_handler lib "c" alias "signal" ( number as Int32, handler as Handle ) as Handle

function Theirs( _ as Int32 )
endfunction

unsafe function Number( signal as std.signal.Signal ) as Int32
	if std.target.os = "macos" then
		if signal = std.signal.Signal.user1 then
			return 30
		endif
		return 31
	endif
	if signal = std.signal.Signal.user1 then
		return 10
	endif
	return 12
endfunction

' Sets the signal to its default, and gives whether it already was
unsafe function WasDefault( signal as std.signal.Signal ) as Boolean
	return std.is_null( put_handler( Number( signal ), __AddressHandle( 0 ) ) )
endfunction

unsafe function Main( ) as Int32
	_ = set_handler( Number( std.signal.Signal.user2 ), Theirs )
	try
		var both = std.signal.watch( { std.signal.Signal.user1, std.signal.Signal.user2 } )
		_ = both
	catch( _ as std.signal.SignalConflictError )
		std.io.println( "conflict" )
	endtry
	std.io.println( "rolled back {}", WasDefault( std.signal.Signal.user1 ) )
	_ = WasDefault( std.signal.Signal.user2 )

	' 1 is SIG_IGN
	_ = put_handler( Number( std.signal.Signal.user1 ), __AddressHandle( 1 ) )
	if true then
		var quiet = std.signal.watch( std.signal.Signal.user1 )
		std.signal.send_self( std.signal.Signal.user1 )
		var nothing = quiet.wait_for( std.time.milliseconds( 50 ) )
		std.io.println( "ignored {}", not nothing.has_value( ) )
		var loud = std.signal.watch( std.signal.Signal.user1, true )
		std.signal.send_self( std.signal.Signal.user1 )
		var something = loud.wait_for( std.time.Seconds( 5 ) )
		std.io.println( "overridden {}", something.has_value( ) )
	endif
	' With no subscriber, this would end the program if it were not ignored
	std.signal.send_self( std.signal.Signal.user1 )
	std.time.sleep( std.time.milliseconds( 50 ) )
	std.io.println( "ignored again {}", true )
	_ = WasDefault( std.signal.Signal.user1 )

	if true then
		var held = std.signal.watch( std.signal.Signal.user1 )
		_ = held
	endif
	std.io.println( "restored {}", WasDefault( std.signal.Signal.user1 ) )
	return 0
endfunction

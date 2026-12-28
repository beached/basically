' import std.signal: signals that the operating system sends the process, as
' notifications that the program waits for, and cancellation of a token

import std.task
import std.time

declare function __SignalSubscribe lib "basically_runtime" alias "basically_signal_subscribe" ( signals as Int64, override_ignored as Boolean, token as Handle, policy as Int64, status as Int64 mutable, failed as Int64 mutable ) as Handle
declare function __SignalUnsubscribe lib "basically_runtime" alias "basically_signal_unsubscribe" ( subscription as Handle )
declare function __SignalWait lib "basically_runtime" alias "basically_signal_wait" ( subscription as Handle, token as Handle, time as Int64 ) as Int64
declare function __SignalReason lib "basically_runtime" alias "basically_signal_reason" ( subscription as Handle ) as Int64
declare function __SignalSendSelf lib "basically_runtime" alias "basically_signal_send_self" ( signal as Int64 ) as Boolean

namespace std.signal
	' Every target has all of them.  is_supported says which it can use
	enum Signal
		interrupt
		terminate
		hangup
		quit
		user1
		user2
		window_change
		console_break
	endenum

	' What a shutdown does with signals after its first
	enum ShutdownPolicy
		cooperative
		terminate_on_interrupt
		terminate_on_repeat
	endenum

	' A signal has a handler that belongs to other code
	class SignalConflictError
		private var text = ""

		function SignalConflictError( )
		endfunction

		function SignalConflictError( signal as std.signal.Signal )
			text = std.format( "The signal {} has a handler of other code", signal as Int64 )
		endfunction

		function message( ) as String
			return text
		endfunction
	endclass

	' The operating system would not register or send a signal
	class SignalError
		private var text = ""

		function SignalError( )
		endfunction

		function SignalError( readonly text as String )
			self.text = text
		endfunction

		function message( ) as String
			return text
		endfunction
	endclass

	' Whether the target has the signal
	function is_supported( signal as std.signal.Signal ) as Boolean
		var windows = std.target.os = "windows"
		switch signal
		case std.signal.Signal.interrupt
			return true
		case std.signal.Signal.console_break
			return windows
		case std.signal.Signal.terminate, std.signal.Signal.hangup, std.signal.Signal.quit, std.signal.Signal.user1, std.signal.Signal.user2, std.signal.Signal.window_change
			return not windows
		endswitch
	endfunction

	' For a constant signal, run while compiling
	function __Check( signal as std.signal.Signal ) as Boolean
		if not std.signal.is_supported( signal ) then
			std.compile_error( "the target does not have this signal" )
		endif
		return true
	endfunction

	function __CheckAll( readonly signals as std.signal.Signal[] ) as Boolean
		foreach signal in signals
			_ = std.signal.__Check( signal )
		next
		return true
	endfunction

	' A bit for each signal
	function __Mask( readonly signals as std.signal.Signal[] ) as Int64
		Pre( signals.size( ) > 0, "no signals" )
		var mask = 0
		foreach signal in signals
			if not std.signal.is_supported( signal ) then
				precondition_violation( "the target does not have this signal" )
			endif
			mask = mask | ( 1 << ( signal as Int64 ) )
		next
		return mask
	endfunction

	unsafe function __Subscribe( mask as Int64, override_ignored as Boolean, token as Handle, policy as std.signal.ShutdownPolicy ) as Handle
		var status = 0
		var failed = 0
		var subscription = __SignalSubscribe( mask, override_ignored, token, policy as Int64, status, failed )
		if status = 1 then
			throw std.signal.SignalConflictError( failed as std.signal.Signal )
		elseif status <> 0 then
			throw std.signal.SignalError( "Cannot register for signals" )
		endif
		return subscription
	endfunction

	' A subscription to signals, which ends when it does.  It can be moved but not
	' copied
	class Watcher
		private var subscription as Handle

		unsafe function Watcher( mask as Int64, override_ignored as Boolean )
			subscription = std.signal.__Subscribe( mask, override_ignored, __AddressHandle( 0 ), std.signal.ShutdownPolicy.cooperative )
		endfunction

		unsafe function ~Watcher( )
			if not is_null( subscription ) then
				__SignalUnsubscribe( subscription )
			endif
		endfunction

		private unsafe function take_signal( token as Handle, time as Int64 ) as Optional( of std.signal.Signal )
			var found = __SignalWait( subscription, token, time )
			if found = -2 then
				throw std.task.CancelledError( )
			elseif found < 0 then
				return Optional( of std.signal.Signal )( )
			endif
			return std.some( found as std.signal.Signal )
		endfunction

		' Waits for a signal, and takes it
		unsafe function wait( ) as std.signal.Signal
			var found = take_signal( __AddressHandle( 0 ), 9223372036854775807 )
			return found.take( )
		endfunction

		' Throws a std.task.CancelledError when the token is cancelled
		unsafe function wait( readonly token as std.task.Token ) as std.signal.Signal
			var found = take_signal( token.__State( ), 9223372036854775807 )
			return found.take( )
		endfunction

		' Nothing when none arrives within the time
		unsafe function wait_for( of R, P )( time as std.time.BasicDuration( of R, P ) ) as Optional( of std.signal.Signal )
			return take_signal( __AddressHandle( 0 ), __TimeAfter( time.ceil( std.time.Duration ).count( ) ) )
		endfunction

		unsafe function wait_for( of R, P )( time as std.time.BasicDuration( of R, P ), readonly token as std.task.Token ) as Optional( of std.signal.Signal )
			return take_signal( token.__State( ), __TimeAfter( time.ceil( std.time.Duration ).count( ) ) )
		endfunction

		' A signal that has arrived, without waiting
		unsafe function poll( ) as Optional( of std.signal.Signal )
			return take_signal( __AddressHandle( 0 ), 0 )
		endfunction
	endclass

	' A subscription whose first signal cancels its token.  It can be moved but
	' not copied
	class Shutdown
		private var stop = std.task.Token( )
		private var subscription as Handle

		unsafe function Shutdown( mask as Int64, policy as std.signal.ShutdownPolicy, override_ignored as Boolean )
			subscription = std.signal.__Subscribe( mask, override_ignored, stop.__State( ), policy )
		endfunction

		unsafe function ~Shutdown( )
			if not is_null( subscription ) then
				__SignalUnsubscribe( subscription )
			endif
		endfunction

		function token( ) as std.task.Token
			return stop
		endfunction

		unsafe function is_cancelled( ) as Boolean
			return stop.is_cancelled( )
		endfunction

		' The signal that cancelled it, when one did
		unsafe function reason( ) as Optional( of std.signal.Signal )
			var found = __SignalReason( subscription )
			if found < 0 then
				return Optional( of std.signal.Signal )( )
			endif
			return std.some( found as std.signal.Signal )
		endfunction
	endclass

	' A constant signal that the target does not have is a compile error, and any
	' other is a precondition violation
	function watch( signal as std.signal.Signal const, override_ignored as Boolean = false ) as std.signal.Watcher
		if std.refl.can_evaluate( signal ) then
			const checked = std.signal.__Check( signal )
			_ = checked
		endif
		var signals as std.signal.Signal[]
		signals.append( signal )
		return std.signal.Watcher( std.signal.__Mask( signals ), override_ignored )
	endfunction

	function watch( signals as std.signal.Signal[] const, override_ignored as Boolean = false ) as std.signal.Watcher
		if std.refl.can_evaluate( signals ) then
			const checked = std.signal.__CheckAll( signals )
			_ = checked
		endif
		return std.signal.Watcher( std.signal.__Mask( signals ), override_ignored )
	endfunction

	' Interrupt, and terminate or console_break, whichever the target has
	function shutdown( policy as std.signal.ShutdownPolicy = std.signal.ShutdownPolicy.terminate_on_interrupt ) as std.signal.Shutdown
		var signals as std.signal.Signal[]
		signals.append( std.signal.Signal.interrupt )
		if std.signal.is_supported( std.signal.Signal.terminate ) then
			signals.append( std.signal.Signal.terminate )
		else
			signals.append( std.signal.Signal.console_break )
		endif
		return std.signal.Shutdown( std.signal.__Mask( signals ), policy, false )
	endfunction

	function shutdown( signals as std.signal.Signal[] const, policy as std.signal.ShutdownPolicy, override_ignored as Boolean = false ) as std.signal.Shutdown
		if std.refl.can_evaluate( signals ) then
			const checked = std.signal.__CheckAll( signals )
			_ = checked
		endif
		return std.signal.Shutdown( std.signal.__Mask( signals ), policy, override_ignored )
	endfunction

	' Sends the signal to this process
	unsafe function send_self( signal as std.signal.Signal const )
		if std.refl.can_evaluate( signal ) then
			const checked = std.signal.__Check( signal )
			_ = checked
		endif
		if not std.signal.is_supported( signal ) then
			precondition_violation( "the target does not have this signal" )
		endif
		if not __SignalSendSelf( signal as Int64 ) then
			throw std.signal.SignalError( "Cannot send a signal" )
		endif
	endfunction
endnamespace

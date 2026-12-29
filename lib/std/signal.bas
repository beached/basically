' import std.signal: signals that the operating system sends the process, as
' notifications that the program waits for, and cancellation of a token

import std.task
import std.time

' In the C++ runtime (basically_signals.cpp) until the port has been tested:
' declare function __SignalSubscribe lib "basically_runtime" alias "basically_signal_subscribe" ( signals as Int64, override_ignored as Boolean, token as Handle, policy as Int64, status as Int64 mutable, failed as Int64 mutable ) as Handle
' declare function __SignalUnsubscribe lib "basically_runtime" alias "basically_signal_unsubscribe" ( subscription as Handle )
' declare function __SignalWait lib "basically_runtime" alias "basically_signal_wait" ( subscription as Handle, token as Handle, time as Int64 ) as Int64
' declare function __SignalReason lib "basically_runtime" alias "basically_signal_reason" ( subscription as Handle ) as Int64
' declare function __SignalSendSelf lib "basically_runtime" alias "basically_signal_send_self" ( signal as Int64 ) as Boolean

' What signals need of the tasks, which are still in the C++ runtime
declare function __WaitForWord lib "basically_runtime" alias "basically_wait_for_word" ( token as Handle, time as Int64, word as Handle )
declare function __WakeWaiters lib "basically_runtime" alias "basically_wake_waiters" ( )
declare function __CancelledExternally lib "basically_runtime" alias "basically_cancelled_externally" ( token as Handle )

namespace std.platform.posix
	declare function pthread_mutex_init lib "c" ( mutex as Handle, attributes as Handle ) as Int32
	declare function pthread_mutex_lock lib "c" ( mutex as Handle ) as Int32
	declare function pthread_mutex_unlock lib "c" ( mutex as Handle ) as Int32
	declare function pthread_create lib "c" ( thread as Handle mutable, attributes as Handle, start as cfunction( argument as Handle ) as Handle, argument as Handle ) as Int32
	declare function pthread_detach lib "c" ( thread as Handle ) as Int32
	declare function pipe lib "c" ( ends as Int32[const 2] mutable ) as Int32
	declare function write lib "c" ( fd as Int32, bytes as Byte[const 1] mutable, count as UInt64 ) as Int64
	declare function fcntl lib "c" ( fd as Int32, command as Int32, argument as Int32 ) as Int32
	' On arm64 macOS a variadic argument goes on the stack, where the ninth
	' parameter does
	declare function fcntl_apple_arm lib "c" alias "fcntl" ( fd as Int32, command as Int32, a as Int64, b as Int64, c as Int64, d as Int64, e as Int64, f as Int64, argument as Int64 ) as Int32
	' The handler stays installed, and system calls that it stops are restarted
	declare function signal lib "c" ( number as Int32, handler as cfunction( number as Int32 ) ) as Handle
	declare function sigaction lib "c" ( number as Int32, action as Handle, previous as Handle ) as Int32
	declare function kill lib "c" ( pid as Int32, number as Int32 ) as Int32
	declare function getpid lib "c" ( ) as Int32
	declare function exit_now lib "c" alias "_exit" ( status as Int32 )
	declare function abort lib "c" ( )
	declare function calloc lib "c" ( count as UInt64, size as UInt64 ) as Handle
	declare function free lib "c" ( memory as Handle )

	unsafe function set_descriptor_option( fd as Int32, command as Int32, value as Int32 ) as Boolean
		when std.target.os = "macos" and std.target.arch = "aarch64" then
			return fcntl_apple_arm( fd, command, 0, 0, 0, 0, 0, 0, value as Int64 ) = 0 as Int32
		else
			return fcntl( fd, command, value ) = 0 as Int32
		endwhen
	endfunction
endnamespace

' The signals that have arrived, a bit for each, which the handler sets.  The
' file descriptor it writes to plus one, or 0.  The registry, once made
declare function __SignalArrivedWord intrinsic "global_slot" ( ) as Handle
declare function __SignalWakeWord intrinsic "global_slot" ( ) as Handle
declare function __SignalRegistryWord intrinsic "global_slot" ( ) as Handle

' The registry is a mutex, whether the dispatcher runs, the first subscription,
' and a disposition for each of the 8 signals.  A disposition is its number of
' subscribers, how many override an ignored signal, whether the handler is
' installed, and the struct sigaction from before, whose handler is first.
' A subscription is the next one, its signals, whether it overrides, its token,
' its policy, what is pending, the reason and where to look next
const __SignalDispatching = 64
const __SignalFirst = 72
const __SignalDispositions = 80
const __SignalDispositionBytes = 184
const __SignalRegistryBytes = 1552
const __SignalSubscriptionBytes = 64

unsafe function __SignalGet( at as Handle, offset as Int64 ) as Int64
	return __AtomicLoadAt( Int64, std.sys.offset( at, offset ), __LoadOrder.seq_cst )
endfunction

unsafe function __SignalPut( at as Handle, offset as Int64, value as Int64 )
	__AtomicStoreAt( std.sys.offset( at, offset ), value, __StoreOrder.seq_cst )
endfunction

unsafe function __SignalLink( at as Handle, offset as Int64 ) as Handle
	return __AddressHandle( __SignalGet( at, offset ) )
endfunction

unsafe function __SignalClear( at as Handle, bits as Int64 )
	var seen = __SignalGet( at, 0 )
	while not __AtomicCompareExchangeAt( at, seen, seen - ( seen & bits ), __MemoryOrder.seq_cst, __LoadOrder.seq_cst )
	wend
endfunction

' The number of a std.signal.Signal, or 0 when the system has none
function __SignalNumber( id as Int64 ) as Int32
	var mac = std.target.os = "macos"
	switch id
	case 0
		return 2 as Int32
	case 1
		return 15 as Int32
	case 2
		return 1 as Int32
	case 3
		return 3 as Int32
	case 4
		var user1 = 10 as Int32
		if mac then
			user1 = 30 as Int32
		endif
		return user1
	case 5
		var user2 = 12 as Int32
		if mac then
			user2 = 31 as Int32
		endif
		return user2
	case 6
		return 28 as Int32
	default
		return 0 as Int32
	endswitch
endfunction

' Records the signal and wakes the dispatcher, using only what a handler can
unsafe function __OnSignal( number as Int32 )
	var errno = __AddressHandle( 0 )
	when std.target.os = "macos" then
		errno = std.platform.macos.errno_address( )
	else
		errno = std.platform.linux.errno_address( )
	endwhen
	var saved = __AtomicLoadAt( Int32, errno, __LoadOrder.relaxed )
	var found = false
	for id = 0 to 8
		if not found and __SignalNumber( id ) = number then
			_ = __AtomicFetchOrAt( __SignalArrivedWord( ), 1 << id, __MemoryOrder.seq_cst )
			found = true
		endif
	next
	' A full pipe is already readable.  EINTR is 4
	var fd = ( __AtomicLoadAt( Int64, __SignalWakeWord( ), __LoadOrder.seq_cst ) - 1 ) as Int32
	var wake as Byte[const 1]
	while std.platform.posix.write( fd, wake, 1 as UInt64 ) < 0 and __Errno( ) = 4 as Int32
	wend
	__AtomicStoreAt( errno, saved, __StoreOrder.relaxed )
endfunction

' The registry, made the first time.  It is never destroyed, as the dispatcher
' can still use it while the program exits
unsafe function __SignalRegistry( ) as Handle
	var word = __SignalRegistryWord( )
	var found = __AtomicLoadAt( Handle, word, __LoadOrder.acquire )
	if not is_null( found ) then
		return found
	endif
	var made = std.platform.posix.calloc( 1 as UInt64, __SignalRegistryBytes as UInt64 )
	std.ensure( not is_null( made ), "Out of memory" )
	std.ensure( std.platform.posix.pthread_mutex_init( made, __AddressHandle( 0 ) ) = 0 as Int32, "a mutex" )
	if __AtomicCompareExchangeAt( word, found, made, __MemoryOrder.acq_rel, __LoadOrder.acquire ) then
		return made
	endif
	std.platform.posix.free( made )
	return found
endfunction

unsafe function __SignalDisposition( registry as Handle, id as Int64 ) as Handle
	return std.sys.offset( registry, __SignalDispositions + id * __SignalDispositionBytes )
endfunction

' With the mutex locked
unsafe function __SignalRestore( id as Int64, disposition as Handle )
	if __SignalGet( disposition, 16 ) <> 0 then
		if std.platform.posix.sigaction( __SignalNumber( id ), std.sys.offset( disposition, 24 ), __AddressHandle( 0 ) ) <> 0 as Int32 then
			std.platform.posix.abort( )
		endif
		__SignalPut( disposition, 16, 0 )
		__SignalClear( __SignalArrivedWord( ), 1 << id )
	endif
endfunction

' Installs or restores, to match who subscribes.  Gives a status of
' std.signal: 0 for done, 1 for a conflict and 2 for a failure.  With the mutex
' locked
unsafe function __SignalUpdate( registry as Handle, id as Int64 ) as Int64
	var disposition = __SignalDisposition( registry, id )
	if __SignalGet( disposition, 0 ) = 0 then
		__SignalRestore( id, disposition )
		return 0
	endif
	var installed = __SignalGet( disposition, 16 ) <> 0
	var number = __SignalNumber( id )
	var before = std.sys.offset( disposition, 24 )
	if not installed then
		if std.platform.posix.sigaction( number, __AddressHandle( 0 ), before ) <> 0 as Int32 then
			return 2
		endif
	endif
	' SIG_DFL is 0, and SIG_IGN 1
	var handler = __SignalGet( before, 0 )
	if handler <> 0 and handler <> 1 then
		' A handler of foreign code
		if installed then
			return 0
		endif
		return 1
	endif
	if handler = 1 and __SignalGet( disposition, 8 ) = 0 then
		__SignalRestore( id, disposition )
		return 0
	endif
	if not installed then
		' SIG_ERR is -1
		if std.sys.address( std.platform.posix.signal( number, __OnSignal ) ) = -1 then
			return 2
		endif
		__SignalPut( disposition, 16, 1 )
	endif
	return 0
endfunction

unsafe function __SignalDispatch( )
	var registry = __SignalRegistry( )
	var to_cancel as Handle[]
	var exit_status = 0 as Int32
	_ = std.platform.posix.pthread_mutex_lock( registry )
	var observed = __AtomicExchangeAt( __SignalArrivedWord( ), 0, __MemoryOrder.seq_cst )
	var subscription = __SignalLink( registry, __SignalFirst )
	while not is_null( subscription )
		var mine = observed & __SignalGet( subscription, 8 )
		var token = __SignalLink( subscription, 24 )
		if mine <> 0 and is_null( token ) then
			_ = __AtomicFetchOrAt( std.sys.offset( subscription, 40 ), mine, __MemoryOrder.seq_cst )
		elseif mine <> 0 then
			var policy = __SignalGet( subscription, 32 )
			for id = 0 to 8
				if ( mine & ( 1 << id ) ) <> 0 then
					if __SignalGet( subscription, 48 ) < 0 then
						__SignalPut( subscription, 48, id )
						__TokenRetain( token )
						to_cancel.append( token )
					elseif policy = 2 or ( policy = 1 and ( id = 0 or id = 7 ) ) then
						exit_status = ( 128 as Int32 ) + __SignalNumber( id )
					endif
				endif
			next
		endif
		subscription = __SignalLink( subscription, 0 )
	wend
	_ = std.platform.posix.pthread_mutex_unlock( registry )
	foreach token in to_cancel
		__TokenCancelAt( token, 0 )
		__TokenRelease( token )
	next
	if exit_status <> 0 as Int32 then
		std.platform.posix.exit_now( exit_status )
	endif
	__WakeWaiters( )
endfunction

' The thread that gives each notification to the subscriptions
unsafe function __SignalDispatcher( argument as Handle ) as Handle
	var fd = std.sys.address( argument ) as Int32
	var bytes as Byte[const 1]
	while true
		var count = std.platform.posix.read( fd, bytes, 1 as UInt64 )
		if count > 0 then
			__SignalDispatch( )
		elseif count = 0 or __Errno( ) <> 4 as Int32 then
			std.platform.posix.abort( )
		endif
	wend
endfunction

' With the mutex locked.  Once made, the pipe and the thread stay
unsafe function __SignalStartDispatcher( registry as Handle ) as Boolean
	if __SignalGet( registry, __SignalDispatching ) <> 0 then
		return true
	endif
	var ends as Int32[const 2]
	if std.platform.posix.pipe( ends ) <> 0 as Int32 then
		return false
	endif
	' F_SETFD with FD_CLOEXEC, and F_SETFL with O_NONBLOCK
	var nonblocking = 2048 as Int32
	if std.target.os = "macos" then
		nonblocking = 4 as Int32
	endif
	var ready = std.platform.posix.set_descriptor_option( ends[0], 2 as Int32, 1 as Int32 ) and std.platform.posix.set_descriptor_option( ends[1], 2 as Int32, 1 as Int32 ) and std.platform.posix.set_descriptor_option( ends[1], 4 as Int32, nonblocking )
	if ready then
		var thread = __AddressHandle( 0 )
		ready = std.platform.posix.pthread_create( thread, __AddressHandle( 0 ), __SignalDispatcher, __AddressHandle( ends[0] as Int64 ) ) = 0 as Int32
		if ready then
			_ = std.platform.posix.pthread_detach( thread )
		endif
	endif
	if not ready then
		_ = std.platform.posix.close( ends[0] )
		_ = std.platform.posix.close( ends[1] )
		return false
	endif
	__AtomicStoreAt( __SignalWakeWord( ), ( ends[1] as Int64 ) + 1, __StoreOrder.seq_cst )
	__SignalPut( registry, __SignalDispatching, 1 )
	return true
endfunction

' With the mutex locked
unsafe function __SignalRemove( registry as Handle, subscription as Handle, signals as Int64 )
	var overriding = __SignalGet( subscription, 16 )
	for id = 0 to 8
		if ( signals & ( 1 << id ) ) <> 0 and __SignalNumber( id ) <> 0 as Int32 then
			var disposition = __SignalDisposition( registry, id )
			__SignalPut( disposition, 0, __SignalGet( disposition, 0 ) - 1 )
			__SignalPut( disposition, 8, __SignalGet( disposition, 8 ) - overriding )
			_ = __SignalUpdate( registry, id )
		endif
	next
endfunction

' Takes one signal that is pending, or gives -1.  Where to look first moves, so
' that each signal gets a turn
unsafe function __SignalTake( subscription as Handle ) as Int64
	var pending = __SignalGet( subscription, 40 )
	var first = __SignalGet( subscription, 56 )
	for n = 0 to 8
		var id = ( first + n ) % 8
		if ( pending & ( 1 << id ) ) <> 0 then
			__SignalClear( std.sys.offset( subscription, 40 ), 1 << id )
			__SignalPut( subscription, 56, id + 1 )
			return id
		endif
	next
	return -1
endfunction

' Subscribes to the signals, a bit for each.  A shutdown gives the token that
' the first one cancels, and a watcher gives null.  status is why the result is
' null, and failed which signal that was.  There is no Windows console backend
' yet, so there it fails
unsafe function __SignalSubscribe( signals as Int64, override_ignored as Boolean, token as Handle, policy as Int64, status as Int64 mutable, failed as Int64 mutable ) as Handle
	when std.target.os = "windows" then
		status = 2
		failed = 0
		return __AddressHandle( 0 )
	else
		var registry = __SignalRegistry( )
		_ = std.platform.posix.pthread_mutex_lock( registry )
		var subscription = __AddressHandle( 0 )
		var why = 0
		var why_id = 0
		if __SignalStartDispatcher( registry ) then
			subscription = std.platform.posix.calloc( 1 as UInt64, __SignalSubscriptionBytes as UInt64 )
			std.ensure( not is_null( subscription ), "Out of memory" )
			__SignalPut( subscription, 8, signals )
			var overriding = 0
			if override_ignored then
				overriding = 1
			endif
			__SignalPut( subscription, 16, overriding )
			__SignalPut( subscription, 24, std.sys.address( token ) )
			__SignalPut( subscription, 32, policy )
			__SignalPut( subscription, 48, -1 )
			var added = 0
			for id = 0 to 8
				if why = 0 and ( signals & ( 1 << id ) ) <> 0 and __SignalNumber( id ) <> 0 as Int32 then
					var disposition = __SignalDisposition( registry, id )
					__SignalPut( disposition, 0, __SignalGet( disposition, 0 ) + 1 )
					__SignalPut( disposition, 8, __SignalGet( disposition, 8 ) + overriding )
					added = added | ( 1 << id )
					why = __SignalUpdate( registry, id )
					why_id = id
				endif
			next
			if why <> 0 then
				__SignalRemove( registry, subscription, added )
				std.platform.posix.free( subscription )
				subscription = __AddressHandle( 0 )
			else
				if not is_null( token ) then
					__TokenRetain( token )
					__CancelledExternally( token )
				endif
				__SignalPut( subscription, 0, __SignalGet( registry, __SignalFirst ) )
				__SignalPut( registry, __SignalFirst, std.sys.address( subscription ) )
			endif
		else
			why = 2
		endif
		_ = std.platform.posix.pthread_mutex_unlock( registry )
		status = why
		if why <> 0 then
			failed = why_id
		endif
		return subscription
	endwhen
endfunction

unsafe function __SignalUnsubscribe( subscription as Handle )
	when std.target.os <> "windows" then
		var registry = __SignalRegistry( )
		_ = std.platform.posix.pthread_mutex_lock( registry )
		' Takes it out of the list
		var before = registry
		var at = __SignalFirst
		while std.sys.address( __SignalLink( before, at ) ) <> std.sys.address( subscription )
			before = __SignalLink( before, at )
			at = 0
		wend
		__SignalPut( before, at, __SignalGet( subscription, 0 ) )
		__SignalRemove( registry, subscription, __SignalGet( subscription, 8 ) )
		_ = std.platform.posix.pthread_mutex_unlock( registry )
		var token = __SignalLink( subscription, 24 )
		if not is_null( token ) then
			__TokenRelease( token )
		endif
		std.platform.posix.free( subscription )
	endwhen
endfunction

' Takes a signal, waiting until a time for one.  Gives its number, -1 when the
' time passed, or -2 when cancelled, which counts before a signal that is pending
unsafe function __SignalWait( subscription as Handle, token as Handle, time as Int64 ) as Int64
	when std.target.os = "windows" then
		return -1
	else
		__WaitForWord( token, time, std.sys.offset( subscription, 40 ) )
		if not is_null( token ) and __TokenIsCancelled( token ) then
			return -2
		endif
		return __SignalTake( subscription )
	endwhen
endfunction

unsafe function __SignalReason( subscription as Handle ) as Int64
	when std.target.os = "windows" then
		return -1
	else
		return __SignalGet( subscription, 48 )
	endwhen
endfunction

' Sends the signal to this process.  Gives whether it could
unsafe function __SignalSendSelf( signal as Int64 ) as Boolean
	when std.target.os = "windows" then
		return false
	else
		var number = __SignalNumber( signal )
		return number <> 0 as Int32 and std.platform.posix.kill( std.platform.posix.getpid( ), number ) = 0 as Int32
	endwhen
endfunction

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

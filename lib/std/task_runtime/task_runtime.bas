' import std.task_runtime: the threads, tasks, cancellation tokens and channels
' under std.task and std.channel, for the standard library's own use.
'
' A task is one block of memory.  This file owns its header, and the compiler
' what follows: the callable, and the result or error it gives.  The task's
' entry, which the compiler writes, does what needs their types.
'
' Two things refer to a task, so it is freed when both are done with it: the
' queue, until a thread takes it out, and the Task object that owns it.  A task
' that is not started has only its owner.
'
' A token is the only thing that threads share.  Each has a parent, whose
' cancellation cancels it too, and a time after which it is cancelled.
'
' Every wait for a task or a channel is in the scheduler's list of waiters, so
' that whether all the threads of a program are stuck can be asked exactly.
'
' A channel is a ring of slots, which it moves bytes in and out of.  What they
' are, and what has to be done with one that is not received, the compiler
' knows.
'
' Times are nanoseconds of the steady clock.  Everything here is memory reached
' by offsets from a Handle, as threads share it

namespace std.platform.posix
	declare function pthread_mutex_destroy lib "c" ( mutex as Handle ) as Int32
	declare function pthread_condattr_init lib "c" ( attributes as Handle ) as Int32
	declare function pthread_condattr_setclock lib "c" ( attributes as Handle, clock_id as Int32 ) as Int32
	declare function pthread_cond_init lib "c" ( condition as Handle, attributes as Handle ) as Int32
	declare function pthread_cond_destroy lib "c" ( condition as Handle ) as Int32
	declare function pthread_cond_signal lib "c" ( condition as Handle ) as Int32
	declare function pthread_cond_broadcast lib "c" ( condition as Handle ) as Int32
	declare function pthread_cond_wait lib "c" ( condition as Handle, mutex as Handle ) as Int32
	declare function pthread_cond_timedwait lib "c" ( condition as Handle, mutex as Handle, deadline as std.platform.posix.Timespec mutable ) as Int32
	declare function pthread_cond_timedwait64 lib "c" alias "__pthread_cond_timedwait64" ( condition as Handle, mutex as Handle, deadline as std.platform.posix.Timespec mutable ) as Int32
	declare function pthread_cond_timedwait_relative lib "c" alias "pthread_cond_timedwait_relative_np" ( condition as Handle, mutex as Handle, duration as std.platform.posix.Timespec mutable ) as Int32
	declare function pthread_main_np lib "c" ( ) as Int32
	declare function gettid lib "c" ( ) as Int32
	declare function sysconf lib "c" ( name as Int32 ) as Int64
	declare function aligned_alloc lib "c" ( alignment as UInt64, size as UInt64 ) as Handle
	declare function memset lib "c" ( memory as Handle, byte as Int32, count as UInt64 ) as Handle
	declare function memcpy lib "c" ( into as Handle, from as Handle, count as UInt64 ) as Handle
	declare function write_text lib "c" alias "write" ( fd as Int32, units as Char8[] mutable, count as UInt64 ) as Int64
	declare function write_view lib "c" alias "write" ( fd as Int32, text as CStringView, count as UInt64 ) as Int64

	' For descriptors and pipes
	class PollFd layout c
		var fd = 0 as Int32
		var events = 0 as Int16
		var revents = 0 as Int16
	endclass

	declare function poll lib "c" ( fds as PollFd[] mutable, count as UInt64, milliseconds as Int32 ) as Int32
	declare function pipe lib "c" ( ends as Int32[const 2] mutable ) as Int32
	declare function pipe2 lib "c" ( ends as Int32[const 2] mutable, flags as Int32 ) as Int32
	declare function write lib "c" ( fd as Int32, bytes as Byte[const 1] mutable, count as UInt64 ) as Int64
	declare function write_memory lib "c" alias "write" ( fd as Int32, memory as Handle, count as UInt64 ) as Int64
	declare function read_memory lib "c" alias "read" ( fd as Int32, memory as Handle, count as UInt64 ) as Int64
	declare function fcntl lib "c" ( fd as Int32, command as Int32, argument as Int32 ) as Int32
	' On arm64 macOS a variadic argument goes on the stack, where the ninth
	' parameter does
	declare function fcntl_apple_arm lib "c" alias "fcntl" ( fd as Int32, command as Int32, a as Int64, b as Int64, c as Int64, d as Int64, e as Int64, f as Int64, argument as Int64 ) as Int32
	declare function sigemptyset lib "c" ( set as Handle ) as Int32
	declare function sigaddset lib "c" ( set as Handle, number as Int32 ) as Int32
	declare function sigismember lib "c" ( set as Handle, number as Int32 ) as Int32
	declare function sigpending lib "c" ( set as Handle ) as Int32
	declare function sigtimedwait lib "c" ( set as Handle, info as Handle, time as std.platform.posix.Timespec mutable ) as Int32
	declare function pthread_sigmask lib "c" ( how as Int32, set as Handle, previous as Handle ) as Int32

	unsafe function set_descriptor_option( fd as Int32, command as Int32, value as Int32 ) as Boolean
		when std.target.os = "macos" and std.target.arch = "aarch64" then
			return fcntl_apple_arm( fd, command, 0, 0, 0, 0, 0, 0, value as Int64 ) = 0 as Int32
		else
			return fcntl( fd, command, value ) = 0 as Int32
		endwhen
	endfunction
endnamespace

const __Never = 9223372036854775807

' ----------------------------------------------------------------------------
' Words of shared memory
' ----------------------------------------------------------------------------

unsafe function __At( base as Handle, offset as Int64 ) as Handle
	return std.sys.offset( base, offset )
endfunction

unsafe function __Get( base as Handle, offset as Int64 ) as Int64
	return __AtomicLoadAt( Int64, std.sys.offset( base, offset ), __LoadOrder.acquire )
endfunction

unsafe function __Put( base as Handle, offset as Int64, value as Int64 )
	__AtomicStoreAt( std.sys.offset( base, offset ), value, __StoreOrder.release )
endfunction

unsafe function __GetHandle( base as Handle, offset as Int64 ) as Handle
	return __AddressHandle( __Get( base, offset ) )
endfunction

unsafe function __PutHandle( base as Handle, offset as Int64, value as Handle )
	__Put( base, offset, std.sys.address( value ) )
endfunction

' Gives what was there before
unsafe function __AddWord( base as Handle, offset as Int64, value as Int64 ) as Int64
	return __AtomicFetchAddAt( std.sys.offset( base, offset ), value, __MemoryOrder.acq_rel )
endfunction

unsafe function __Allocate( size as Int64 ) as Handle
	var memory = std.platform.posix.calloc( 1 as UInt64, size as UInt64 )
	std.ensure( not std.is_null( memory ), "Out of memory" )
	return memory
endfunction

' Zeroed memory with more alignment than calloc gives
unsafe function __AllocateAligned( alignment as Int64, size as Int64 ) as Handle
	var rounded = ( size + alignment - 1 ) / alignment * alignment
	var memory = std.platform.posix.aligned_alloc( alignment as UInt64, rounded as UInt64 )
	std.ensure( not std.is_null( memory ), "Out of memory" )
	_ = std.platform.posix.memset( memory, 0 as Int32, rounded as UInt64 )
	return memory
endfunction

' ----------------------------------------------------------------------------
' Time, mutexes and conditions
' ----------------------------------------------------------------------------

unsafe function __Now( ) as Int64
	when std.target.os = "macos" then
		return std.platform.macos.monotonic_nanos( )
	elsewhen std.target.os = "windows" then
		return std.platform.windows.monotonic_nanos( )
	else
		return std.platform.linux.monotonic_nanos( )
	endwhen
endfunction

' The time of the steady clock that is a duration from now
unsafe function __TimeAfter( duration as Int64 ) as Int64
	var start = __Now( )
	if duration > __Never - start then
		return __Never
	elseif duration < 0 then
		return start
	endif
	return start + duration
endfunction

' A pthread_mutex_t and a pthread_cond_t each fit in 64 bytes
unsafe function __MutexInit( mutex as Handle )
	std.ensure( std.platform.posix.pthread_mutex_init( mutex, __AddressHandle( 0 ) ) = 0 as Int32, "a mutex" )
endfunction

unsafe function __Lock( mutex as Handle )
	_ = std.platform.posix.pthread_mutex_lock( mutex )
endfunction

unsafe function __Unlock( mutex as Handle )
	_ = std.platform.posix.pthread_mutex_unlock( mutex )
endfunction

' A condition whose times are those of the steady clock.  macOS has no such
' conditions, so there a time is waited for as a duration
unsafe function __ConditionInit( condition as Handle )
	when std.target.os = "macos" then
		std.ensure( std.platform.posix.pthread_cond_init( condition, __AddressHandle( 0 ) ) = 0 as Int32, "a condition" )
	else
		var attributes as Int64[const 2]
		var at = std.sys.handle_to( attributes )
		_ = std.platform.posix.pthread_condattr_init( at )
		' CLOCK_MONOTONIC
		_ = std.platform.posix.pthread_condattr_setclock( at, 1 as Int32 )
		std.ensure( std.platform.posix.pthread_cond_init( condition, at ) = 0 as Int32, "a condition" )
	endwhen
endfunction

unsafe function __ConditionSignal( condition as Handle )
	_ = std.platform.posix.pthread_cond_signal( condition )
endfunction

unsafe function __ConditionBroadcast( condition as Handle )
	_ = std.platform.posix.pthread_cond_broadcast( condition )
endfunction

' Waits on the condition until a time, with the mutex locked
unsafe function __ConditionWait( condition as Handle, mutex as Handle, deadline as Int64 )
	if deadline = __Never then
		_ = std.platform.posix.pthread_cond_wait( condition, mutex )
		return
	endif
	var time = std.platform.posix.Timespec( )
	when std.target.os = "macos" then
		var remaining = deadline - __Now( )
		if remaining < 0 then
			remaining = 0
		endif
		time.sec = remaining / 1000000000
		time.nsec = remaining % 1000000000
		_ = std.platform.posix.pthread_cond_timedwait_relative( condition, mutex, time )
	else
		time.sec = deadline / 1000000000
		time.nsec = deadline % 1000000000
		' The 32-bit targets whose time_t is a long have another function for
		' a 64-bit one
		when std.target.arch = "arm" or std.target.arch = "armeb" or std.target.arch = "thumb" or std.target.arch = "thumbeb" or std.target.arch = "i386" or std.target.arch = "mips" or std.target.arch = "mipsel" or std.target.arch = "powerpc" or std.target.arch = "powerpcle" or std.target.arch = "sparc" then
			_ = std.platform.posix.pthread_cond_timedwait64( condition, mutex, time )
		else
			_ = std.platform.posix.pthread_cond_timedwait( condition, mutex, time )
		endwhen
	endwhen
endfunction

' Tells the processor that this is a loop that waits
unsafe function __Pause( )
	when std.target.arch = "x86_64" or std.target.arch = "i386" then
		asm "pause"
	elsewhen std.target.arch = "aarch64" then
		asm "yield"
	endwhen
endfunction

' ----------------------------------------------------------------------------
' The threads' own words, and what the whole program shares
' ----------------------------------------------------------------------------

declare function __RuntimeWord intrinsic "global_slot" ( ) as Handle
' Of the task that the thread runs: its token, or null, and its number, or 0
declare function __TaskTokenWord intrinsic "tls_slot" ( ) as Handle
declare function __TaskNumberWord intrinsic "tls_slot" ( ) as Handle
' Whether the thread is one of the pool's
declare function __TaskPoolWord intrinsic "tls_slot" ( ) as Handle
' Whether it is Main's: 0 until asked, then 1 or 2
declare function __TaskMainWord intrinsic "tls_slot" ( ) as Handle
' Whether this is a program, which has a Main, and not a library
declare function __IsProgram intrinsic "is_program" ( ) as Boolean

' The scheduler, the sleepers and the pool
const __SchedulerMutex = 0
const __WaitingHead = 64
const __WaitingTail = 72
const __CountedWaiting = 80
const __TasksMade = 88
const __ChannelsMade = 96
const __SleepMutex = 128
const __SleepCondition = 192
const __PoolMutex = 256
const __PoolAdded = 320
const __QueueHead = 384
const __QueueTail = 392
const __QueueSize = 400
const __PoolThreads = 408
const __PoolIdle = 416
' Threads of the pool that wait, so others can take their place
const __PoolBlocked = 424
const __PoolLimit = 432
' Copies of the queue's size and of the busy threads, to read without the mutex
const __QueuedCount = 440
const __BusyCount = 448
' The first of the threads that wait for descriptors
const __PollingHead = 456
const __RuntimeBytes = 512

' Made the first time, and never destroyed, as threads can still use it while
' the program exits
unsafe function __Runtime( ) as Handle
	var word = __RuntimeWord( )
	var found = __AtomicLoadAt( Handle, word, __LoadOrder.acquire )
	if not std.is_null( found ) then
		return found
	endif
	var made = __AllocateAligned( 64, __RuntimeBytes )
	__MutexInit( __At( made, __SchedulerMutex ) )
	__MutexInit( __At( made, __SleepMutex ) )
	__ConditionInit( __At( made, __SleepCondition ) )
	__MutexInit( __At( made, __PoolMutex ) )
	__ConditionInit( __At( made, __PoolAdded ) )
	' _SC_NPROCESSORS_ONLN
	var name = 84 as Int32
	if std.target.os = "macos" then
		name = 58 as Int32
	endif
	var processors = 1
	when std.target.os <> "windows" then
		processors = std.platform.posix.sysconf( name )
	endwhen
	if processors < 1 then
		processors = 1
	endif
	__Put( made, __PoolLimit, processors )
	if __AtomicCompareExchangeAt( word, found, made, __MemoryOrder.acq_rel, __LoadOrder.acquire ) then
		return made
	endif
	std.platform.posix.free( made )
	return found
endfunction

unsafe function __InPoolThread( ) as Boolean
	return __Get( __TaskPoolWord( ), 0 ) <> 0
endfunction

unsafe function __IsMainThread( ) as Boolean
	var word = __TaskMainWord( )
	var known = __Get( word, 0 )
	if known = 0 then
		var is_main = false
		when std.target.os = "macos" then
			is_main = std.platform.posix.pthread_main_np( ) <> 0 as Int32
		elsewhen std.target.os = "linux" then
			is_main = std.platform.posix.gettid( ) = std.platform.posix.getpid( )
		endwhen
		known = 2
		if is_main then
			known = 1
		endif
		__Put( word, 0, known )
	endif
	return known = 1
endfunction

' Only a program can be sure that it knows all the threads that could wake its
' own, so only it checks for deadlocks, and a library never does
unsafe function __DetectsDeadlocks( ) as Boolean
	return __IsProgram( )
endfunction

' Whether the thread is Main's or one of the pool's, whose waits can show that
' the program is stuck
unsafe function __CountedThread( ) as Boolean
	return __InPoolThread( ) or ( __DetectsDeadlocks( ) and __IsMainThread( ) )
endfunction

' ----------------------------------------------------------------------------
' Sleeping until something that is not one word changes
' ----------------------------------------------------------------------------

' What a sleeper looks at has changed.  Taking the mutex makes sure that no
' thread is between looking and waiting
unsafe function __WakeWaiters( )
	var runtime = __Runtime( )
	__Lock( __At( runtime, __SleepMutex ) )
	__Unlock( __At( runtime, __SleepMutex ) )
	__ConditionBroadcast( __At( runtime, __SleepCondition ) )
endfunction

' ----------------------------------------------------------------------------
' Tokens
' ----------------------------------------------------------------------------
' A token's parent, when it is cancelled, how many refer to it, whether
' something that is not one of the program's threads can cancel it, and the
' tokens of the tasks that its task uses the results of, which are not wanted
' either when it is cancelled.  Those do not change once there is a second
' reference to it
const __TokenParent = 0
const __TokenCancelled = 8
const __TokenReferences = 16
const __TokenExternal = 24
const __TokenSources = 32
const __TokenBytes = 40

unsafe function __TokenRetain( token as Handle )
	if not std.is_null( token ) then
		_ = __AtomicFetchAddAt( __At( token, __TokenReferences ), 1, __MemoryOrder.relaxed )
	endif
endfunction

unsafe function __TokenMake( parent as Handle, sources as Int64 ) as Handle
	' A token is the first thing a task needs, so a CONST that runs one is
	' refused here, for using a task
	_ = __Runtime( )
	__TokenRetain( parent )
	var token = __Allocate( __TokenBytes + sources * 8 )
	__PutHandle( token, __TokenParent, parent )
	__Put( token, __TokenCancelled, __Never )
	__Put( token, __TokenReferences, 1 )
	__Put( token, __TokenSources, sources )
	return token
endfunction

' A token that is cancelled when parent is, which can be null
unsafe function __TokenNew( parent as Handle ) as Handle
	return __TokenMake( parent, 0 )
endfunction

' Without recursion, as both chains can be long
unsafe function __TokenRelease( token as Handle )
	var pending as Handle[]
	var current = token
	while not std.is_null( current )
		var following = __AddressHandle( 0 )
		if __AddWord( current, __TokenReferences, -1 ) = 1 then
			following = __GetHandle( current, __TokenParent )
			var sources = __Get( current, __TokenSources )
			for n = 0 to sources
				pending.append( __GetHandle( current, __TokenBytes + n * 8 ) )
			next
			std.platform.posix.free( current )
		endif
		if std.is_null( following ) and pending.size( ) > 0 then
			following = pending[pending.size( ) - 1]
			_ = pending.pop( )
		endif
		current = following
	wend
endfunction

' When it, or one it comes from, is or was cancelled
unsafe function __CancelTime( token as Handle ) as Int64
	var result = __Never
	var current = token
	while not std.is_null( current )
		var time = __Get( current, __TokenCancelled )
		if time < result then
			result = time
		endif
		current = __GetHandle( current, __TokenParent )
	wend
	return result
endfunction

unsafe function __TokenIsCancelled( token as Handle ) as Boolean
	var time = __CancelTime( token )
	' The clock is only read when there is a time to compare it to
	return time <> __Never and ( time = 0 or time <= __Now( ) )
endfunction

unsafe function __IsExternal( token as Handle ) as Boolean
	var current = token
	while not std.is_null( current )
		if __Get( current, __TokenExternal ) <> 0 then
			return true
		endif
		current = __GetHandle( current, __TokenParent )
	wend
	return false
endfunction

' Something other than the program's threads can cancel the token, so a thread
' that waits for that is not stuck
unsafe function __CancelledExternally( token as Handle )
	__Put( token, __TokenExternal, 1 )
endfunction

' Cancels it at a time, or now when that has passed.  The earliest time counts
unsafe function __TokenCancelAt( token as Handle, time as Int64 )
	if std.is_null( token ) then
		return
	endif
	var pending as Handle[]
	pending.append( token )
	while pending.size( ) > 0
		var following = pending[pending.size( ) - 1]
		_ = pending.pop( )
		var at = __At( following, __TokenCancelled )
		var known = __Get( following, __TokenCancelled )
		while time < known and not __AtomicCompareExchangeWeakAt( at, known, time, __MemoryOrder.acq_rel, __LoadOrder.relaxed )
		wend
		var sources = __Get( following, __TokenSources )
		for n = 0 to sources
			pending.append( __GetHandle( following, __TokenBytes + n * 8 ) )
		next
	wend
	__WakeWaiters( )
	__WakeAll( )
endfunction

' ----------------------------------------------------------------------------
' Waiters
' ----------------------------------------------------------------------------
' A thread that waits, in the scheduler's list.  It is on the stack of that
' thread.  Its words are the links, the condition that wakes it, or null for a
' channel, whose own conditions do, what it waits for, or null when that is
' several things, two tokens, what the kind of wait needs, whether the thread is
' counted, whether it has a time limit, the kind, the number of the task,
' whether it is Main's, and whether it is still waiting
const __WaiterPrevious = 0
const __WaiterNext = 8
const __WaiterCondition = 16
const __WaiterSubject = 24
const __WaiterToken0 = 32
const __WaiterToken1 = 40
const __WaiterContext = 48
const __WaiterCount = 56
const __WaiterCounted = 64
const __WaiterLimit = 72
const __WaiterKind = 80
const __WaiterNumber = 88
const __WaiterMain = 96
const __WaiterActive = 104
const __WaiterUntilError = 112
const __WaiterWords = 15

const __WaitForTask = 1
const __WaitForTasks = 2
const __WaitToSend = 3
const __WaitToReceive = 4

unsafe function __WaiterFill( waiter as Handle, subject as Handle, token0 as Handle, token1 as Handle, kind as Int64, has_limit as Boolean )
	__PutHandle( waiter, __WaiterSubject, subject )
	__PutHandle( waiter, __WaiterToken0, token0 )
	__PutHandle( waiter, __WaiterToken1, token1 )
	__Put( waiter, __WaiterKind, kind )
	if __CountedThread( ) then
		__Put( waiter, __WaiterCounted, 1 )
	endif
	if has_limit then
		__Put( waiter, __WaiterLimit, 1 )
	endif
	__Put( waiter, __WaiterNumber, __Get( __TaskNumberWord( ), 0 ) )
	if __DetectsDeadlocks( ) and __IsMainThread( ) then
		__Put( waiter, __WaiterMain, 1 )
	endif
	__Put( waiter, __WaiterActive, 1 )
endfunction

' Whether what it waits for has happened
unsafe function __WaiterReady( waiter as Handle ) as Boolean
	var subject = __GetHandle( waiter, __WaiterSubject )
	var kind = __Get( waiter, __WaiterKind )
	if kind = __WaitForTask then
		return __TaskIsDone( subject )
	elseif kind = __WaitForTasks then
		return __TasksEnded( __GetHandle( waiter, __WaiterContext ), __Get( waiter, __WaiterCount ), __Get( waiter, __WaiterUntilError ) <> 0 )
	elseif kind = __WaitToSend then
		return __Get( subject, __ChannelReceivers ) = 0 or __ChannelHasSpace( subject )
	endif
	return __ChannelHasItem( subject ) or __Get( subject, __ChannelSenders ) = 0
endfunction

' With the scheduler's mutex locked
unsafe function __LinkWaiter( runtime as Handle, waiter as Handle )
	var tail = __GetHandle( runtime, __WaitingTail )
	__PutHandle( waiter, __WaiterPrevious, tail )
	__Put( waiter, __WaiterNext, 0 )
	if std.is_null( tail ) then
		__PutHandle( runtime, __WaitingHead, waiter )
	else
		__PutHandle( tail, __WaiterNext, waiter )
	endif
	__PutHandle( runtime, __WaitingTail, waiter )
	if __Get( waiter, __WaiterCounted ) <> 0 then
		_ = __AddWord( runtime, __CountedWaiting, 1 )
	endif
endfunction

' With the scheduler's mutex locked
unsafe function __UnlinkWaiter( runtime as Handle, waiter as Handle )
	var previous = __GetHandle( waiter, __WaiterPrevious )
	var following = __GetHandle( waiter, __WaiterNext )
	if std.is_null( previous ) then
		__PutHandle( runtime, __WaitingHead, following )
	else
		__PutHandle( previous, __WaiterNext, following )
	endif
	if std.is_null( following ) then
		__PutHandle( runtime, __WaitingTail, previous )
	else
		__PutHandle( following, __WaiterPrevious, previous )
	endif
	if __Get( waiter, __WaiterCounted ) <> 0 then
		_ = __AddWord( runtime, __CountedWaiting, -1 )
	endif
endfunction

' Wakes what waits for subject, which looks again
unsafe function __Wake( subject as Handle )
	var runtime = __Runtime( )
	__Lock( __At( runtime, __SchedulerMutex ) )
	var waiter = __GetHandle( runtime, __WaitingHead )
	while not std.is_null( waiter )
		var condition = __GetHandle( waiter, __WaiterCondition )
		var waits_for = __Get( waiter, __WaiterSubject )
		if not std.is_null( condition ) and ( waits_for = std.sys.address( subject ) or waits_for = 0 ) then
			__ConditionSignal( condition )
		endif
		waiter = __GetHandle( waiter, __WaiterNext )
	wend
	__Unlock( __At( runtime, __SchedulerMutex ) )
endfunction

' A token was cancelled, or has a new time to be
unsafe function __WakeAll( )
	var runtime = __Runtime( )
	__Lock( __At( runtime, __SchedulerMutex ) )
	__WakePolling( runtime )
	var waiter = __GetHandle( runtime, __WaitingHead )
	while not std.is_null( waiter )
		var condition = __GetHandle( waiter, __WaiterCondition )
		if not std.is_null( condition ) then
			__ConditionSignal( condition )
		else
			' Locking the channel's mutex briefly guarantees that the waiter is
			' not between checking cancellation and sleeping
			var channel = __GetHandle( waiter, __WaiterSubject )
			var kind = __Get( waiter, __WaiterKind )
			if kind = __WaitToSend or kind = __WaitToReceive then
				__Lock( __At( channel, __ChannelMutex ) )
				__Unlock( __At( channel, __ChannelMutex ) )
				if kind = __WaitToSend then
					__ConditionBroadcast( __At( channel, __ChannelSendCondition ) )
				else
					__ConditionBroadcast( __At( channel, __ChannelReceiveCondition ) )
				endif
			endif
		endif
		waiter = __GetHandle( waiter, __WaiterNext )
	wend
	__Unlock( __At( runtime, __SchedulerMutex ) )
endfunction

' Nothing but another thread of the program can end its wait
unsafe function __IsStuck( waiter as Handle ) as Boolean
	if __Get( waiter, __WaiterLimit ) <> 0 then
		return false
	endif
	var token0 = __GetHandle( waiter, __WaiterToken0 )
	var token1 = __GetHandle( waiter, __WaiterToken1 )
	if __CancelTime( token0 ) <> __Never or __IsExternal( token0 ) or __CancelTime( token1 ) <> __Never or __IsExternal( token1 ) then
		return false
	endif
	' Ready BEFORE active: a waking channel waiter clears active before it
	' changes the positions, so in this order old active cannot be seen with a
	' new not ready
	if __WaiterReady( waiter ) then
		return false
	endif
	return __Get( waiter, __WaiterActive ) <> 0
endfunction

' Says who waits for what, on standard error.  It writes bytes, and makes no
' String, as a String brings the Unicode tables into every program with tasks
unsafe function __PrintError( text as std.CStringView )
	when std.target.os <> "windows" then
		_ = std.platform.posix.write_view( 2 as Int32, text, text.size( ) as UInt64 )
	endwhen
endfunction

' A number that is not negative
unsafe function __PrintNumber( number as Int64 )
	var reversed as Char8[]
	var rest = number
	repeat
		reversed.append( ( 48 + rest % 10 ) as Char8 )
		rest = rest / 10
	until rest = 0
	var digits as Char8[]
	for n = 0 to reversed.size( )
		digits.append( reversed[reversed.size( ) - 1 - n] )
	next
	when std.target.os <> "windows" then
		_ = std.platform.posix.write_text( 2 as Int32, digits, digits.size( ) as UInt64 )
	endwhen
endfunction

' With the scheduler's mutex locked
unsafe function __ReportDeadlock( runtime as Handle )
	' Main first, then in the order the tasks were made
	var stuck as Handle[]
	var numbers as Int64[]
	var waiter = __GetHandle( runtime, __WaitingHead )
	while not std.is_null( waiter )
		if __Get( waiter, __WaiterCounted ) <> 0 and __IsStuck( waiter ) then
			var number = __Get( waiter, __WaiterNumber )
			stuck.append( waiter )
			numbers.append( number )
			var at = stuck.size( ) - 1
			while at > 0 and numbers[at - 1] > number
				numbers[at] = numbers[at - 1]
				stuck[at] = stuck[at - 1]
				at = at - 1
			wend
			numbers[at] = number
			stuck[at] = waiter
		endif
		waiter = __GetHandle( waiter, __WaiterNext )
	wend
	var channels as Handle[]
	__PrintError( "Fatal error: task/channel deadlock detected\n" )
	' Enough to find the cause, when thousands of tasks are stuck
	const most_shown = 20
	for n = 0 to stuck.size( )
		if n < most_shown then
			var w = stuck[n]
			if numbers[n] = 0 then
				__PrintError( "Main" )
			else
				__PrintError( "Task #" )
				__PrintNumber( numbers[n] )
				if __Get( w, __WaiterMain ) <> 0 then
					__PrintError( ", run by Main" )
				endif
			endif
			var kind = __Get( w, __WaiterKind )
			var subject = __GetHandle( w, __WaiterSubject )
			if kind = __WaitForTask then
				__PrintError( ": waiting for task #" )
				__PrintNumber( __Get( subject, __TaskNumber ) )
				__PrintError( "\n" )
			elseif kind = __WaitForTasks then
				__PrintError( ": waiting for one of several tasks\n" )
			elseif kind = __WaitToSend or kind = __WaitToReceive then
				if kind = __WaitToSend then
					__PrintError( ": waiting to send on channel #" )
				else
					__PrintError( ": waiting to receive on channel #" )
				endif
				__PrintNumber( __Get( subject, __ChannelNumber ) )
				__PrintError( "\n" )
				var listed = false
				foreach channel in channels
					if std.sys.address( channel ) = std.sys.address( subject ) then
						listed = true
					endif
				next
				if not listed then
					channels.append( subject )
				endif
			else
				__PrintError( ": waiting\n" )
			endif
		endif
	next
	if stuck.size( ) > most_shown then
		__PrintError( "and " )
		__PrintNumber( stuck.size( ) - most_shown )
		__PrintError( " more\n" )
	endif
	foreach channel in channels
		var senders = __Get( channel, __ChannelSenders )
		var receivers = __Get( channel, __ChannelReceivers )
		__PrintError( "Channel #" )
		__PrintNumber( __Get( channel, __ChannelNumber ) )
		__PrintError( ": " )
		__PrintNumber( __ChannelQueued( channel ) )
		__PrintError( "/" )
		__PrintNumber( __Get( channel, __ChannelCapacity ) )
		__PrintError( " queued; " )
		__PrintNumber( senders )
		if senders = 1 then
			__PrintError( " sender, " )
		else
			__PrintError( " senders, " )
		endif
		__PrintNumber( receivers )
		if receivers = 1 then
			__PrintError( " receiver\n" )
		else
			__PrintError( " receivers\n" )
		endif
	next
	__PrintError( "No runnable tasks or independent wake sources remain.\n" )
endfunction

' With the scheduler's mutex locked.  Main and every busy thread of the pool
' being stuck is a deadlock, as nothing is left that could wake one
unsafe function __CheckLocked( runtime as Handle )
	if not __DetectsDeadlocks( ) then
		return
	endif
	var waiting = __Get( runtime, __CountedWaiting )
	' Quickly, without a lock, when there cannot be one
	if waiting = 0 or __Get( runtime, __QueuedCount ) > 0 or waiting < __Get( runtime, __BusyCount ) + 1 then
		return
	endif
	var busy = -1
	__Lock( __At( runtime, __PoolMutex ) )
	if __Get( runtime, __QueueSize ) = 0 then
		busy = __Get( runtime, __PoolThreads ) - __Get( runtime, __PoolIdle )
	endif
	__Unlock( __At( runtime, __PoolMutex ) )
	if busy < 0 or waiting < busy + 1 then
		return
	endif
	var stuck = 0
	var waiter = __GetHandle( runtime, __WaitingHead )
	while not std.is_null( waiter )
		if __Get( waiter, __WaiterCounted ) <> 0 and __IsStuck( waiter ) then
			stuck = stuck + 1
		endif
		waiter = __GetHandle( waiter, __WaiterNext )
	wend
	if stuck = busy + 1 then
		__ReportDeadlock( runtime )
		std.platform.posix.abort( )
	endif
endfunction

unsafe function __CheckForDeadlock( )
	if __DetectsDeadlocks( ) then
		var runtime = __Runtime( )
		__Lock( __At( runtime, __SchedulerMutex ) )
		__CheckLocked( runtime )
		__Unlock( __At( runtime, __SchedulerMutex ) )
	endif
endfunction

' 0 when what it waits for has happened, 1 when a token is cancelled, 2 when the
' time has passed, and -1 while it goes on waiting
unsafe function __WaitOver( waiter as Handle, time as Int64 ) as Int64
	if __TokenIsCancelled( __GetHandle( waiter, __WaiterToken0 ) ) or __TokenIsCancelled( __GetHandle( waiter, __WaiterToken1 ) ) then
		return 1
	elseif __WaiterReady( waiter ) then
		return 0
	elseif time <> __Never and __Now( ) >= time then
		return 2
	endif
	return -1
endfunction

' The earliest of a time and when its tokens are cancelled
unsafe function __Earliest( time as Int64, token0 as Handle, token1 as Handle ) as Int64
	var deadline = time
	var first = __CancelTime( token0 )
	if first < deadline then
		deadline = first
	endif
	var second = __CancelTime( token1 )
	if second < deadline then
		deadline = second
	endif
	return deadline
endfunction

' Waits, with the scheduler's mutex locked, until what the filled waiter is for
' happens, one of its tokens is cancelled, or the time.  Gives what __WaitOver
' does.  Other threads look at the waiter too, with the mutex locked
unsafe function __WaitIn( runtime as Handle, waiter as Handle, time as Int64 ) as Int64
	var mutex = __At( runtime, __SchedulerMutex )
	var result = __WaitOver( waiter, time )
	if result >= 0 then
		return result
	endif
	var condition_memory as Int64[const 8]
	var condition = std.sys.handle_to( condition_memory )
	__ConditionInit( condition )
	__PutHandle( waiter, __WaiterCondition, condition )
	__Unlock( mutex )
	__BeginBlocked( )
	__Lock( mutex )
	__LinkWaiter( runtime, waiter )
	__CheckLocked( runtime )
	result = __WaitOver( waiter, time )
	while result < 0
		__ConditionWait( condition, mutex, __Earliest( time, __GetHandle( waiter, __WaiterToken0 ), __GetHandle( waiter, __WaiterToken1 ) ) )
		result = __WaitOver( waiter, time )
	wend
	__UnlinkWaiter( runtime, waiter )
	__Unlock( mutex )
	_ = std.platform.posix.pthread_cond_destroy( condition )
	__EndBlocked( )
	__Lock( mutex )
	return result
endfunction

' Whether a wait for an event is over: its token is cancelled, or its word, when
' there is one, is not 0
unsafe function __EventIsOver( token as Handle, word as Handle ) as Boolean
	return __TokenIsCancelled( token ) or ( not std.is_null( word ) and __AtomicLoadAt( Int64, word, __LoadOrder.seq_cst ) <> 0 )
endfunction

' Waits until the word is not 0, the token is cancelled, or the time.  A null
' token never is, and a null word stays 0.  The pool is told that the thread is
' blocked.  Whatever changes the word then calls __WakeWaiters
unsafe function __WaitForWord( token as Handle, time as Int64, word as Handle )
	if __EventIsOver( token, word ) or ( time <> __Never and __Now( ) >= time ) then
		return
	endif
	var runtime = __Runtime( )
	var mutex = __At( runtime, __SleepMutex )
	__BeginBlocked( )
	__Lock( mutex )
	while not __EventIsOver( token, word ) and __Now( ) < time
		__ConditionWait( __At( runtime, __SleepCondition ), mutex, __Earliest( time, token, __AddressHandle( 0 ) ) )
	wend
	__Unlock( mutex )
	__EndBlocked( )
endfunction

' Sleeps, unless the token is cancelled, which wakes it.  A null token never is
unsafe function __TokenSleep( token as Handle, duration as Int64 )
	__WaitForWord( token, __TimeAfter( duration ), __AddressHandle( 0 ) )
endfunction

' ----------------------------------------------------------------------------
' Descriptors
' ----------------------------------------------------------------------------
' A thread that waits for descriptors also waits for a pipe of its own, which
' cancelling a token writes to.  It is not in the list of waiters that deadlock
' detection looks at, as something outside the program can end its wait
const __PollingPrevious = 0
const __PollingNext = 8
const __PollingWake = 16

' What a wait for descriptors, a read or a write gives
const __DescriptorReady = 0
const __DescriptorCancelled = 1
const __DescriptorTimedOut = 2
const __DescriptorFailed = 3

' With the scheduler's mutex locked
unsafe function __WakePolling( runtime as Handle )
	when std.target.os <> "windows" then
		var polling = __GetHandle( runtime, __PollingHead )
		while not std.is_null( polling )
			var byte as Byte[const 1]
			' It does not block, and a full pipe wakes just as well
			_ = std.platform.posix.write( __Get( polling, __PollingWake ) as Int32, byte, 1 as UInt64 )
			polling = __GetHandle( polling, __PollingNext )
		wend
	endwhen
endfunction

' The token of the task that the thread runs, which is null outside one
unsafe function __CurrentToken( ) as Handle
	return __GetHandle( __TaskTokenWord( ), 0 )
endfunction

' The errno of a call that would have had to wait
function __WouldBlock( ) as Int32
	if std.target.os = "macos" then
		return 35 as Int32
	endif
	return 11 as Int32
endfunction

unsafe function __SetNonblocking( fd as Int32 ) as Boolean
	when std.target.os = "windows" then
		return false
	else
		var nonblocking = 2048 as Int32
		if std.target.os = "macos" then
			nonblocking = 4 as Int32
		endif
		' F_SETFL
		return std.platform.posix.set_descriptor_option( fd, 4 as Int32, nonblocking )
	endwhen
endfunction

' Makes a pipe whose ends are closed by exec, and which block.  Writing to one
' on macOS gives EPIPE rather than a signal.  Gives 0, or the errno
unsafe function __OpenPipe( reader as Int32 mutable, writer as Int32 mutable ) as Int32
	when std.target.os = "windows" then
		return -1 as Int32
	else
		var ends as Int32[const 2]
		when std.target.os = "linux" then
			' O_CLOEXEC
			if std.platform.posix.pipe2( ends, 524288 as Int32 ) <> 0 as Int32 then
				return __Errno( )
			endif
		else
			if std.platform.posix.pipe( ends ) <> 0 as Int32 then
				return __Errno( )
			endif
			' F_SETFD with FD_CLOEXEC, and F_SETNOSIGPIPE
			if not std.platform.posix.set_descriptor_option( ends[0], 2 as Int32, 1 as Int32 ) or not std.platform.posix.set_descriptor_option( ends[1], 2 as Int32, 1 as Int32 ) or not std.platform.posix.set_descriptor_option( ends[1], 73 as Int32, 1 as Int32 ) then
				var code = __Errno( )
				_ = std.platform.posix.close( ends[0] )
				_ = std.platform.posix.close( ends[1] )
				return code
			endif
		endwhen
		reader = ends[0]
		writer = ends[1]
		return 0 as Int32
	endwhen
endfunction

' Milliseconds from now to a time, rounded up, or -1 for never
unsafe function __PollTime( time as Int64 ) as Int32
	if time = __Never then
		return -1 as Int32
	endif
	var left = time - __Now( )
	if time = 0 or left <= 0 then
		return 0 as Int32
	endif
	var milliseconds = left / 1000000
	if milliseconds >= 1000000000 then
		return 1000000000 as Int32
	endif
	return ( milliseconds + 1 ) as Int32
endfunction

' Waits until one of the descriptors has one of its events, the current task or
' the token is cancelled, or the time.  A null token never is.  The revents say
' which are ready.  code is the errno when it fails
unsafe function __WaitForDescriptors( fds as std.platform.posix.PollFd[] mutable, token as Handle, time as Int64, code as Int32 mutable ) as Int64
	when std.target.os = "windows" then
		return __DescriptorFailed
	else
		var current = __CurrentToken( )
		var count = fds.size( )
		if __TokenIsCancelled( current ) or __TokenIsCancelled( token ) then
			return __DescriptorCancelled
		endif
		' What is ready now needs no pipe to wake it
		var ready = std.platform.posix.poll( fds, count as UInt64, 0 as Int32 )
		if ready > 0 as Int32 then
			return __DescriptorReady
		endif
		if ready = 0 as Int32 and time <> __Never and __Now( ) >= time then
			return __DescriptorTimedOut
		endif
		var wake_reader = 0 as Int32
		var wake_writer = 0 as Int32
		code = __OpenPipe( wake_reader, wake_writer )
		if code <> 0 as Int32 then
			return __DescriptorFailed
		endif
		if not __SetNonblocking( wake_writer ) then
			code = __Errno( )
			_ = std.platform.posix.close( wake_reader )
			_ = std.platform.posix.close( wake_writer )
			return __DescriptorFailed
		endif
		var memory as Int64[const 3]
		var polling = std.sys.handle_to( memory )
		__Put( polling, __PollingWake, wake_writer as Int64 )
		var runtime = __Runtime( )
		var mutex = __At( runtime, __SchedulerMutex )
		__BeginBlocked( )
		__Lock( mutex )
		var first = __GetHandle( runtime, __PollingHead )
		__PutHandle( polling, __PollingNext, first )
		if not std.is_null( first ) then
			__PutHandle( first, __PollingPrevious, polling )
		endif
		__PutHandle( runtime, __PollingHead, polling )
		__Unlock( mutex )

		var wake = std.platform.posix.PollFd( )
		wake.fd = wake_reader
		wake.events = 1 as Int16
		fds.append( wake )
		var result = -1
		' Cancelling after this look writes to the pipe, so it is not missed
		while result < 0
			if __TokenIsCancelled( current ) or __TokenIsCancelled( token ) then
				result = __DescriptorCancelled
				continue
			endif
			var wait = __PollTime( __Earliest( time, current, token ) )
			ready = std.platform.posix.poll( fds, ( count + 1 ) as UInt64, wait )
			if ready < 0 as Int32 then
				code = __Errno( )
				' EINTR
				if code <> 4 as Int32 then
					result = __DescriptorFailed
				endif
				continue
			endif
			for n = 0 to count
				if fds[n].revents <> 0 as Int16 then
					result = __DescriptorReady
				endif
			next
			if fds[count].revents <> 0 as Int16 then
				var drained as Byte[const 1]
				_ = std.platform.posix.read( wake_reader, drained, 1 as UInt64 )
			endif
			if result < 0 and time <> __Never and __Now( ) >= time then
				result = __DescriptorTimedOut
			endif
		wend
		_ = fds.pop( )

		__Lock( mutex )
		var previous = __GetHandle( polling, __PollingPrevious )
		var following = __GetHandle( polling, __PollingNext )
		if std.is_null( previous ) then
			__PutHandle( runtime, __PollingHead, following )
		else
			__PutHandle( previous, __PollingNext, following )
		endif
		if not std.is_null( following ) then
			__PutHandle( following, __PollingPrevious, previous )
		endif
		__Unlock( mutex )
		_ = std.platform.posix.close( wake_reader )
		_ = std.platform.posix.close( wake_writer )
		__EndBlocked( )
		return result
	endwhen
endfunction

' Waits for one descriptor.  events is POLLIN, 1, or POLLOUT, 4
unsafe function __WaitForDescriptor( fd as Int32, events as Int16, token as Handle, time as Int64, code as Int32 mutable ) as Int64
	var fds as std.platform.posix.PollFd[]
	var one = std.platform.posix.PollFd( )
	one.fd = fd
	one.events = events
	fds.append( one )
	return __WaitForDescriptors( fds, token, time, code )
endfunction

' Reads up to size bytes from a descriptor that does not block, waiting for the
' first.  count is how many there were, 0 at the end.  Gives a status above
unsafe function __ReadDescriptor( fd as Int32, into as Handle, size as Int64, token as Handle, time as Int64, count as Int64 mutable, code as Int32 mutable ) as Int64
	count = 0
	when std.target.os = "windows" then
		return __DescriptorFailed
	else
		loop
			' Looked at even when there is data, so that a busy writer does not
			' keep a cancelled reader going
			if __TokenIsCancelled( __CurrentToken( ) ) or __TokenIsCancelled( token ) then
				return __DescriptorCancelled
			endif
			var got = std.platform.posix.read_memory( fd, into, size as UInt64 )
			if got >= 0 then
				count = got
				return __DescriptorReady
			endif
			code = __Errno( )
			if code = __WouldBlock( ) then
				var status = __WaitForDescriptor( fd, 1 as Int16, token, time, code )
				if status <> __DescriptorReady then
					return status
				endif
			elseif code <> 4 as Int32 then
				return __DescriptorFailed
			endif
		endloop
	endwhen
endfunction

' write( ), which gives EPIPE when there is no reader, without the SIGPIPE that
' would end the program.  code is the errno when it gives -1
unsafe function __WriteWithoutSignal( fd as Int32, from as Handle, size as Int64, code as Int32 mutable ) as Int64
	when std.target.os = "windows" then
		return -1
	elsewhen std.target.os = "macos" then
		' __OpenPipe turned the signal off
		var written = std.platform.posix.write_memory( fd, from, size as UInt64 )
		if written < 0 then
			code = __Errno( )
		endif
		return written
	else
		' A sigset_t is 128 bytes, and SIGPIPE is 13
		var pipe_memory as Int64[const 16]
		var previous_memory as Int64[const 16]
		var pending_memory as Int64[const 16]
		var only_pipe = std.sys.handle_to( pipe_memory )
		var previous = std.sys.handle_to( previous_memory )
		var pending = std.sys.handle_to( pending_memory )
		_ = std.platform.posix.sigemptyset( only_pipe )
		_ = std.platform.posix.sigaddset( only_pipe, 13 as Int32 )
		' SIG_BLOCK
		_ = std.platform.posix.pthread_sigmask( 0 as Int32, only_pipe, previous )
		_ = std.platform.posix.sigpending( pending )
		var was_pending = std.platform.posix.sigismember( pending, 13 as Int32 ) = 1 as Int32
		var written = std.platform.posix.write_memory( fd, from, size as UInt64 )
		if written < 0 then
			code = __Errno( )
			' EPIPE.  Takes the signal that this write made
			if code = 32 as Int32 and not was_pending then
				var none = std.platform.posix.Timespec( )
				_ = std.platform.posix.sigtimedwait( only_pipe, __AddressHandle( 0 ), none )
			endif
		endif
		' SIG_SETMASK
		_ = std.platform.posix.pthread_sigmask( 2 as Int32, previous, __AddressHandle( 0 ) )
		return written
	endwhen
endfunction

' Writes all size bytes to a descriptor that does not block.  count is how many
' were written, which is fewer when it does not give __DescriptorReady
unsafe function __WriteDescriptor( fd as Int32, from as Handle, size as Int64, token as Handle, time as Int64, count as Int64 mutable, code as Int32 mutable ) as Int64
	count = 0
	while count < size
		if __TokenIsCancelled( __CurrentToken( ) ) or __TokenIsCancelled( token ) then
			return __DescriptorCancelled
		endif
		var written = __WriteWithoutSignal( fd, std.sys.offset( from, count ), size - count, code )
		if written >= 0 then
			count = count + written
		elseif code = __WouldBlock( ) then
			var status = __WaitForDescriptor( fd, 4 as Int16, token, time, code )
			if status <> __DescriptorReady then
				return status
			endif
		elseif code <> 4 as Int32 then
			return __DescriptorFailed
		endif
	wend
	return __DescriptorReady
endfunction

' ----------------------------------------------------------------------------
' The pool
' ----------------------------------------------------------------------------

' With the pool's mutex locked
unsafe function __SyncCounts( runtime as Handle )
	__Put( runtime, __QueuedCount, __Get( runtime, __QueueSize ) )
	__Put( runtime, __BusyCount, __Get( runtime, __PoolThreads ) - __Get( runtime, __PoolIdle ) )
endfunction

' With the pool's mutex locked.  Reserves a thread's place, so the thread can be
' made outside the mutex
unsafe function __ReserveThread( runtime as Handle ) as Boolean
	if __Get( runtime, __QueueSize ) <= __Get( runtime, __PoolIdle ) or __Get( runtime, __PoolThreads ) >= __Get( runtime, __PoolLimit ) + __Get( runtime, __PoolBlocked ) then
		return false
	endif
	_ = __AddWord( runtime, __PoolThreads, 1 )
	__SyncCounts( runtime )
	return true
endfunction

unsafe function __SpawnThread( runtime as Handle )
	var thread = __AddressHandle( 0 )
	when std.target.os <> "windows" then
		if std.platform.posix.pthread_create( thread, __AddressHandle( 0 ), __PoolThread, runtime ) = 0 as Int32 then
			_ = std.platform.posix.pthread_detach( thread )
		else
			' The system would not make one
			__Lock( __At( runtime, __PoolMutex ) )
			_ = __AddWord( runtime, __PoolThreads, -1 )
			__SyncCounts( runtime )
			__Unlock( __At( runtime, __PoolMutex ) )
		endif
	endwhen
endfunction

' Takes tasks from the queue and runs them
unsafe function __PoolThread( argument as Handle ) as Handle
	var runtime = argument
	var mutex = __At( runtime, __PoolMutex )
	__Put( __TaskPoolWord( ), 0, 1 )
	__Lock( mutex )
	while true
		while __Get( runtime, __QueueSize ) = 0
			if __Get( runtime, __PoolThreads ) > __Get( runtime, __PoolLimit ) + __Get( runtime, __PoolBlocked ) then
				' It took the place of one that waited, which is back
				_ = __AddWord( runtime, __PoolThreads, -1 )
				__SyncCounts( runtime )
				__Unlock( mutex )
				__CheckForDeadlock( )
				return argument
			endif
			_ = __AddWord( runtime, __PoolIdle, 1 )
			__SyncCounts( runtime )
			' It no longer counts as busy, so the others can be all stuck
			__Unlock( mutex )
			__CheckForDeadlock( )
			__Lock( mutex )
			if __Get( runtime, __QueueSize ) = 0 then
				__ConditionWait( __At( runtime, __PoolAdded ), mutex, __Never )
			endif
			_ = __AddWord( runtime, __PoolIdle, -1 )
			__SyncCounts( runtime )
		wend
		var task = __GetHandle( runtime, __QueueHead )
		var after = __Get( task, __TaskQueued )
		__Put( runtime, __QueueHead, after )
		if after = 0 then
			__Put( runtime, __QueueTail, 0 )
		endif
		_ = __AddWord( runtime, __QueueSize, -1 )
		__SyncCounts( runtime )
		__Unlock( mutex )
		if __Claim( task ) then
			__RunTask( task )
		endif
		__TaskReleaseReference( task )
		__Lock( mutex )
	wend
endfunction

' Threads are only made when there is work that no idle one can take.  The
' system may not make one.  A task still runs then, in the thread that waits for
' it
unsafe function __PoolAdd( task as Handle )
	var runtime = __Runtime( )
	var mutex = __At( runtime, __PoolMutex )
	__Lock( mutex )
	__Put( task, __TaskQueued, 0 )
	var tail = __GetHandle( runtime, __QueueTail )
	if std.is_null( tail ) then
		__PutHandle( runtime, __QueueHead, task )
	else
		__PutHandle( tail, __TaskQueued, task )
	endif
	__PutHandle( runtime, __QueueTail, task )
	_ = __AddWord( runtime, __QueueSize, 1 )
	__SyncCounts( runtime )
	var spawn = __ReserveThread( runtime )
	__Unlock( mutex )
	__ConditionSignal( __At( runtime, __PoolAdded ) )
	if spawn then
		__SpawnThread( runtime )
	endif
endfunction

' Around waiting.  A task that has not started can be what ends the wait, and
' needs a thread even when every thread of the pool waits
unsafe function __BeginBlocked( )
	if __InPoolThread( ) then
		var runtime = __Runtime( )
		__Lock( __At( runtime, __PoolMutex ) )
		_ = __AddWord( runtime, __PoolBlocked, 1 )
		var spawn = __ReserveThread( runtime )
		__Unlock( __At( runtime, __PoolMutex ) )
		if spawn then
			__SpawnThread( runtime )
		endif
	endif
endfunction

unsafe function __EndBlocked( )
	if __InPoolThread( ) then
		var runtime = __Runtime( )
		__Lock( __At( runtime, __PoolMutex ) )
		_ = __AddWord( runtime, __PoolBlocked, -1 )
		__Unlock( __At( runtime, __PoolMutex ) )
	endif
endfunction

unsafe function __PoolHasThreads( ) as Boolean
	var runtime = __Runtime( )
	__Lock( __At( runtime, __PoolMutex ) )
	var has = __Get( runtime, __PoolThreads ) > 0
	__Unlock( __At( runtime, __PoolMutex ) )
	return has
endfunction

' How many tasks can run at once
unsafe function __TaskThreads( ) as Int64
	return __Get( __Runtime( ), __PoolLimit )
endfunction

' ----------------------------------------------------------------------------
' Tasks
' ----------------------------------------------------------------------------
' The header of a task.  Its state is a phase, and whether the owner has let go
' of it or something waits for it.  Then: how many refer to it, its number, its
' token, whether it was given to the pool, when it was done, the task to start
' when it is, which it has a reference to, or 1 once it is done, the next one in
' the queue, and where its block is
const __TaskEntry = 0
const __TaskState = 8
const __TaskReferences = 16
const __TaskNumber = 24
const __TaskCancellation = 32
const __TaskInPool = 40
const __TaskFinished = 48
const __TaskNext = 56
const __TaskQueued = 64
const __TaskBlockAt = 72
const __TaskHeaderBytes = 80

' The phases
const __TaskWaiting = 0
const __TaskRunning = 1
const __TaskComplete = 2
const __TaskPhases = 3
const __TaskDetached = 4
' Something waits for it, alone or with others
const __TaskWatched = 8

' What an entry is asked to do: run the callable, keep its result or error and
' destroy the callable; destroy a callable that was never called; or destroy a
' result or error that nothing took
const __RunCallable = 0
const __AbandonCallable = 1
const __DiscardResult = 2

declare function __CallEntry intrinsic "call_task_entry" ( entry as Handle, block as Handle, operation as Int32 )

unsafe function __TaskBlock( task as Handle ) as Handle
	return __At( task, __Get( task, __TaskBlockAt ) )
endfunction

unsafe function __CallTask( task as Handle, operation as Int64 )
	__CallEntry( __GetHandle( task, __TaskEntry ), __TaskBlock( task ), operation as Int32 )
endfunction

' Memory for a task whose callable, and result or error, take size bytes.  The
' compiler makes the callable in its block, then starts it
unsafe function __TaskAllocate( entry as Handle, size as Int64, align as Int64 ) as Handle
	var alignment = align
	if alignment < 16 then
		alignment = 16
	endif
	var header = ( __TaskHeaderBytes + alignment - 1 ) / alignment * alignment
	var task = __AllocateAligned( alignment, header + size )
	__PutHandle( task, __TaskEntry, entry )
	__Put( task, __TaskReferences, 1 )
	__Put( task, __TaskFinished, __Never )
	__Put( task, __TaskBlockAt, header )
	__Put( task, __TaskNumber, __AddWord( __Runtime( ), __TasksMade, 1 ) + 1 )
	return task
endfunction

unsafe function __TaskReleaseReference( task as Handle )
	var current = task
	while not std.is_null( current ) and __AddWord( current, __TaskReferences, -1 ) = 1
		__TokenRelease( __GetHandle( current, __TaskCancellation ) )
		' One that never ran did not start the next
		var following = __Get( current, __TaskNext )
		if following = 1 then
			following = 0
		endif
		std.platform.posix.free( current )
		current = __AddressHandle( following )
	wend
endfunction

' Only one thread can start a task: one of the pool, or one that waits for it
unsafe function __Claim( task as Handle ) as Boolean
	var at = __At( task, __TaskState )
	var state = __Get( task, __TaskState )
	while ( state & __TaskPhases ) = __TaskWaiting
		if __AtomicCompareExchangeWeakAt( at, state, state | __TaskRunning, __MemoryOrder.acq_rel, __LoadOrder.acquire ) then
			return true
		endif
	wend
	return false
endfunction

unsafe function __TaskIsDone( task as Handle ) as Boolean
	return ( __Get( task, __TaskState ) & __TaskPhases ) = __TaskComplete
endfunction

' The caller claimed it, and has a reference to it
unsafe function __RunTask( task as Handle )
	' Waits for channels watch the token of the task they are in, which can be
	' inside another when a thread runs what it waits for
	var outer = __Get( __TaskTokenWord( ), 0 )
	var outer_number = __Get( __TaskNumberWord( ), 0 )
	__Put( __TaskTokenWord( ), 0, __Get( task, __TaskCancellation ) )
	__Put( __TaskNumberWord( ), 0, __Get( task, __TaskNumber ) )
	__CallTask( task, __RunCallable )
	__Put( __TaskTokenWord( ), 0, outer )
	__Put( __TaskNumberWord( ), 0, outer_number )
	__Put( task, __TaskFinished, __Now( ) )
	var before = __AddWord( task, __TaskState, __TaskComplete - __TaskRunning )
	if ( before & __TaskDetached ) <> 0 then
		__CallTask( task, __DiscardResult )
	elseif ( before & __TaskWatched ) <> 0 then
		__Wake( task )
	endif
	var following = __AtomicExchangeAt( __At( task, __TaskNext ), 1, __MemoryOrder.acq_rel )
	if following <> 0 then
		__AddToPool( __AddressHandle( following ) )
	endif
endfunction

' With a reference to it, which the pool then has.  A thread that waited for it
' can have run it already
unsafe function __AddToPool( task as Handle )
	if ( __Get( task, __TaskState ) & __TaskPhases ) = __TaskWaiting then
		__PoolAdd( task )
	else
		__TaskReleaseReference( task )
	endif
endfunction

unsafe function __Watch( task as Handle )
	_ = __AtomicFetchOrAt( __At( task, __TaskState ), __TaskWatched, __MemoryOrder.acq_rel )
endfunction

' Waits for a task that a thread runs, or will, until a time.  Task waits do not
' watch the token of the task they are in
unsafe function __WaitUntilDone( task as Handle, time as Int64 )
	if __TaskIsDone( task ) then
		return
	endif
	var runtime = __Runtime( )
	__Lock( __At( runtime, __SchedulerMutex ) )
	__Watch( task )
	var memory as Int64[const __WaiterWords]
	var waiter = std.sys.handle_to( memory )
	__WaiterFill( waiter, task, __AddressHandle( 0 ), __AddressHandle( 0 ), __WaitForTask, time <> __Never )
	_ = __WaitIn( runtime, waiter, time )
	__Unlock( __At( runtime, __SchedulerMutex ) )
endfunction

' Gives it to the pool, unless it was already, or something will
unsafe function __TaskStart( task as Handle )
	if __Get( task, __TaskInPool ) = 0 then
		__Put( task, __TaskInPool, 1 )
		_ = __AddWord( task, __TaskReferences, 1 )
		__PoolAdd( task )
	endif
endfunction

' Starts it when first is done, whose result it uses
unsafe function __TaskStartAfter( task as Handle, first as Handle )
	__Put( task, __TaskInPool, 1 )
	_ = __AddWord( task, __TaskReferences, 1 )
	if not __TaskIsDone( first ) then
		__TaskStart( first )
	endif
	var expected = 0
	if not __AtomicCompareExchangeAt( __At( first, __TaskNext ), expected, std.sys.address( task ), __MemoryOrder.acq_rel, __LoadOrder.acquire ) then
		' It is done
		__AddToPool( task )
	endif
endfunction

' The token that dropping the task cancels.  The task keeps a reference to it
unsafe function __TaskSetToken( task as Handle, token as Handle )
	__TokenRetain( token )
	__PutHandle( task, __TaskCancellation, token )
endfunction

' A new reference to the task's token
unsafe function __TaskToken( task as Handle ) as Handle
	var token = __GetHandle( task, __TaskCancellation )
	__TokenRetain( token )
	return token
endfunction

' Returns when the task is done.  When no thread has started it yet this one
' runs it, so a task that waits for others never needs a free thread
unsafe function __TaskWait( task as Handle )
	if __Claim( task ) then
		__RunTask( task )
	else
		__WaitUntilDone( task, __Never )
	endif
endfunction

' Waits for the task until a time, and gives whether it was done by then.  It
' does not run the task itself, as that could take longer
unsafe function __TaskWaitUntil( task as Handle, time as Int64 ) as Boolean
	if not __TaskIsDone( task ) then
		__TaskStart( task )
		if not __PoolHasThreads( ) then
			' Nothing else can
			__TaskWait( task )
		else
			__WaitUntilDone( task, time )
		endif
	endif
	return __TaskIsDone( task ) and __Get( task, __TaskFinished ) <= time
endfunction

' Of the tasks whose Handles are at tasks, the first to be done that ends a
' wait: any, or with until_error one that failed.  Gives its index, or -1
unsafe function __FirstToEnd( tasks as Handle, count as Int64, until_error as Boolean ) as Int64
	var result = -1
	for n = 0 to count
		var task = __GetHandle( tasks, n * 8 )
		if __TaskIsDone( task ) then
			' A done task's block starts with the tag of its error, 0 for none
			if not until_error or __Get( __TaskBlock( task ), 0 ) <> 0 then
				if result < 0 then
					result = n
				elseif __Get( task, __TaskFinished ) < __Get( __GetHandle( tasks, result * 8 ), __TaskFinished ) then
					result = n
				endif
			endif
		endif
	next
	return result
endfunction

unsafe function __TasksEnded( tasks as Handle, count as Int64, until_error as Boolean ) as Boolean
	if __FirstToEnd( tasks, count, until_error ) >= 0 then
		return true
	endif
	for n = 0 to count
		if not __TaskIsDone( __GetHandle( tasks, n * 8 ) ) then
			return false
		endif
	next
	return true
endfunction

' Waits until each of the tasks is done, or one is that ends the wait.  Gives
' the index of that one, or -1.  It does not run them itself, as a task that
' ends the wait could then not
unsafe function __TasksWait( tasks as Handle[], count as Int64, until_error as Boolean ) as Int64
	var at = std.sys.handle_of( tasks )
	for n = 0 to count
		if not __TaskIsDone( tasks[n] ) then
			__TaskStart( tasks[n] )
			__Watch( tasks[n] )
		endif
	next
	if not __PoolHasThreads( ) then
		' Nothing else can run them
		for n = 0 to count
			if not __TasksEnded( at, count, until_error ) then
				__TaskWait( tasks[n] )
			endif
		next
	endif
	if not __TasksEnded( at, count, until_error ) then
		var runtime = __Runtime( )
		__Lock( __At( runtime, __SchedulerMutex ) )
		var memory as Int64[const __WaiterWords]
		var waiter = std.sys.handle_to( memory )
		__WaiterFill( waiter, __AddressHandle( 0 ), __AddressHandle( 0 ), __AddressHandle( 0 ), __WaitForTasks, false )
		__PutHandle( waiter, __WaiterContext, at )
		__Put( waiter, __WaiterCount, count )
		if until_error then
			__Put( waiter, __WaiterUntilError, 1 )
		endif
		_ = __WaitIn( runtime, waiter, __Never )
		__Unlock( __At( runtime, __SchedulerMutex ) )
	endif
	return __FirstToEnd( at, count, until_error )
endfunction

' Its owner has taken the result or error
unsafe function __TaskFree( task as Handle )
	__TaskReleaseReference( task )
endfunction

' Its owner does not want the result.  A task that has not started never does,
' and one that has is cancelled and waited for
unsafe function __TaskDrop( task as Handle )
	if __Claim( task ) then
		__CallTask( task, __AbandonCallable )
	else
		__TokenCancelAt( __GetHandle( task, __TaskCancellation ), 0 )
		__WaitUntilDone( task, __Never )
		__CallTask( task, __DiscardResult )
	endif
	__TaskReleaseReference( task )
endfunction

' Lets it run on its own.  Whoever is last, this or the thread that runs it,
' destroys the result
unsafe function __TaskDetach( task as Handle )
	if not __TaskIsDone( task ) then
		__TaskStart( task )
	endif
	var before = __AtomicFetchOrAt( __At( task, __TaskState ), __TaskDetached, __MemoryOrder.acq_rel )
	if ( before & __TaskPhases ) = __TaskComplete then
		__CallTask( task, __DiscardResult )
	elseif not __PoolHasThreads( ) and __Claim( task ) then
		__RunTask( task )
	endif
	__TaskReleaseReference( task )
endfunction

' The token of a task that uses the results of others: cancelling it cancels
' theirs.  When theirs all have the same parent, so has it
unsafe function __TokenOfTasks( tasks as Handle[], count as Int64 ) as Handle
	var parent = 0
	if count > 0 then
		parent = __Get( __GetHandle( tasks[0], __TaskCancellation ), __TokenParent )
	endif
	for n = 1 to count
		if __Get( __GetHandle( tasks[n], __TaskCancellation ), __TokenParent ) <> parent then
			parent = 0
		endif
	next
	var result = __TokenMake( __AddressHandle( parent ), count )
	for n = 0 to count
		var source = __GetHandle( tasks[n], __TaskCancellation )
		__TokenRetain( source )
		__PutHandle( result, __TokenBytes + n * 8, source )
	next
	return result
endfunction

' ----------------------------------------------------------------------------
' Channels
' ----------------------------------------------------------------------------
' A bounded lock-free ring, of Vyukov's sequence-numbered slots, with a mutex and
' two conditions that are only used when a thread must block.  A bit of the
' position to fill records that no Receiver remains, so that senders commit
' atomically with respect to closing.  The words that different threads write
' are on different cache lines
const __ChannelCapacity = 0
const __ChannelMask = 8
const __ChannelSlotBytes = 16
const __ChannelSlots = 24
const __ChannelSequences = 32
const __ChannelNumber = 40
const __ChannelEnqueue = 64
const __ChannelDequeue = 128
const __ChannelSenders = 192
const __ChannelReceivers = 200
' The ends, and the last Receiver while it destroys what is left.  The channel is
' freed when there are none
const __ChannelReferences = 208
const __ChannelWaitingSenders = 216
const __ChannelWaitingReceivers = 224
const __ChannelMutex = 256
const __ChannelSendCondition = 320
const __ChannelReceiveCondition = 384
' With the mutex locked: how many were woken and have not looked since.  Each
' takes a value or a slot when it does, so no more need waking
const __ChannelPendingSenders = 448
const __ChannelPendingReceivers = 456
const __ChannelBytes = 512

const __ChannelClosedBit = 1 << 62

' What a channel operation gives
const __ChannelDone = 0
const __ChannelClosed = 1
const __ChannelCancelled = 2
const __ChannelTimedOut = 3

const __ChannelFull = 4

' A channel of capacity values of size bytes, with one Sender and one Receiver.
' Null when the slots would be larger than memory can be
unsafe function __ChannelAllocate( capacity as Int64, size as Int64, align as Int64 ) as Handle
	if capacity < 1 or size < 1 or align < 1 then
		return __AddressHandle( 0 )
	endif
	if capacity > __Never / size or capacity > __Never / 8 then
		return __AddressHandle( 0 )
	endif
	var alignment = align
	if alignment < 16 then
		alignment = 16
	endif
	var channel = __AllocateAligned( 64, __ChannelBytes )
	__Put( channel, __ChannelCapacity, capacity )
	if ( capacity & ( capacity - 1 ) ) = 0 then
		__Put( channel, __ChannelMask, capacity - 1 )
	endif
	__Put( channel, __ChannelSlotBytes, size )
	__PutHandle( channel, __ChannelSlots, __AllocateAligned( alignment, capacity * size ) )
	var sequences = __Allocate( capacity * 8 )
	for i = 0 to capacity
		__AtomicStoreAt( __At( sequences, i * 8 ), i * 2, __StoreOrder.relaxed )
	next
	__PutHandle( channel, __ChannelSequences, sequences )
	__Put( channel, __ChannelSenders, 1 )
	__Put( channel, __ChannelReceivers, 1 )
	__Put( channel, __ChannelReferences, 2 )
	__MutexInit( __At( channel, __ChannelMutex ) )
	__ConditionInit( __At( channel, __ChannelSendCondition ) )
	__ConditionInit( __At( channel, __ChannelReceiveCondition ) )
	__Put( channel, __ChannelNumber, __AddWord( __Runtime( ), __ChannelsMade, 1 ) + 1 )
	return channel
endfunction

unsafe function __ChannelDestroy( channel as Handle )
	_ = std.platform.posix.pthread_cond_destroy( __At( channel, __ChannelSendCondition ) )
	_ = std.platform.posix.pthread_cond_destroy( __At( channel, __ChannelReceiveCondition ) )
	_ = std.platform.posix.pthread_mutex_destroy( __At( channel, __ChannelMutex ) )
	std.platform.posix.free( __GetHandle( channel, __ChannelSequences ) )
	std.platform.posix.free( __GetHandle( channel, __ChannelSlots ) )
	std.platform.posix.free( channel )
endfunction

unsafe function __SlotIndex( channel as Handle, position as Int64 ) as Int64
	var capacity = __AtomicLoadAt( Int64, __At( channel, __ChannelCapacity ), __LoadOrder.relaxed )
	if capacity = 1 then
		return 0
	endif
	var mask = __AtomicLoadAt( Int64, __At( channel, __ChannelMask ), __LoadOrder.relaxed )
	if mask <> 0 then
		return position & mask
	endif
	return position % capacity
endfunction

unsafe function __Sequence( channel as Handle, index as Int64 ) as Handle
	return __At( __GetHandle( channel, __ChannelSequences ), index * 8 )
endfunction

unsafe function __ChannelSlot( channel as Handle, index as Int64 ) as Handle
	return __At( __GetHandle( channel, __ChannelSlots ), index * __Get( channel, __ChannelSlotBytes ) )
endfunction

unsafe function __CopySlot( channel as Handle, into as Handle, from as Handle )
	var size = __Get( channel, __ChannelSlotBytes )
	' A constant size is copied without a call
	if size = 8 then
		_ = std.platform.posix.memcpy( into, from, 8 as UInt64 )
	else
		_ = std.platform.posix.memcpy( into, from, size as UInt64 )
	endif
endfunction

' Gives competing threads time to move the ring on before a lost claim is tried
' again
unsafe function __PauseAfterClaim( )
	for i = 0 to 64
		__Pause( )
	next
endfunction

' Gives __ChannelDone, __ChannelFull or __ChannelClosed
unsafe function __TryEnqueue( channel as Handle, item as Handle ) as Int64
	var enqueue = __At( channel, __ChannelEnqueue )
	var position = __AtomicLoadAt( Int64, enqueue, __LoadOrder.relaxed )
	while true
		if ( position & __ChannelClosedBit ) <> 0 then
			return __ChannelClosed
		endif
		var index = __SlotIndex( channel, position )
		var sequence = __Sequence( channel, index )
		var expected = position * 2
		var difference = __AtomicLoadAt( Int64, sequence, __LoadOrder.acquire ) - expected
		if difference = 0 then
			if __AtomicCompareExchangeWeakAt( enqueue, position, position + 1, __MemoryOrder.release, __LoadOrder.relaxed ) then
				__CopySlot( channel, __ChannelSlot( channel, index ), item )
				__AtomicStoreAt( sequence, expected + 1, __StoreOrder.seq_cst )
				return __ChannelDone
			endif
			__PauseAfterClaim( )
		elseif difference < 0 then
			return __ChannelFull
		else
			position = __AtomicLoadAt( Int64, enqueue, __LoadOrder.relaxed )
		endif
	wend
endfunction

unsafe function __TryDequeue( channel as Handle, into as Handle ) as Boolean
	var dequeue = __At( channel, __ChannelDequeue )
	var position = __AtomicLoadAt( Int64, dequeue, __LoadOrder.relaxed )
	while true
		var index = __SlotIndex( channel, position )
		var sequence = __Sequence( channel, index )
		var expected = position * 2 + 1
		var difference = __AtomicLoadAt( Int64, sequence, __LoadOrder.acquire ) - expected
		if difference = 0 then
			if __AtomicCompareExchangeWeakAt( dequeue, position, position + 1, __MemoryOrder.release, __LoadOrder.relaxed ) then
				__CopySlot( channel, into, __ChannelSlot( channel, index ) )
				__AtomicStoreAt( sequence, ( position + __Get( channel, __ChannelCapacity ) ) * 2, __StoreOrder.seq_cst )
				return true
			endif
			__PauseAfterClaim( )
		elseif difference < 0 then
			return false
		else
			position = __AtomicLoadAt( Int64, dequeue, __LoadOrder.relaxed )
		endif
	wend
endfunction

' Whether the oldest value, or the next slot to fill, can be used.  A position is
' claimed before its value is copied, so the positions alone do not tell.  The
' sequence is loaded seq_cst, as a waiter counts itself before it looks, and the
' other side publishes before it reads the count
unsafe function __ChannelHasItem( channel as Handle ) as Boolean
	var position = __Get( channel, __ChannelDequeue )
	var sequence = __AtomicLoadAt( Int64, __Sequence( channel, __SlotIndex( channel, position ) ), __LoadOrder.seq_cst )
	return sequence - ( position * 2 + 1 ) >= 0
endfunction

unsafe function __ChannelHasSpace( channel as Handle ) as Boolean
	var position = __Get( channel, __ChannelEnqueue )
	position = position - ( position & __ChannelClosedBit )
	var sequence = __AtomicLoadAt( Int64, __Sequence( channel, __SlotIndex( channel, position ) ), __LoadOrder.seq_cst )
	return sequence - position * 2 >= 0
endfunction

unsafe function __ChannelQueued( channel as Handle ) as Int64
	var filled = __Get( channel, __ChannelEnqueue )
	filled = filled - ( filled & __ChannelClosedBit )
	var emptied = __Get( channel, __ChannelDequeue )
	if filled < emptied then
		return 0
	endif
	var capacity = __Get( channel, __ChannelCapacity )
	if filled - emptied > capacity then
		return capacity
	endif
	return filled - emptied
endfunction

' With the mutex locked, whether to notify one more that waits.  When it gives
' true the caller does
unsafe function __ClaimReceiverWake( channel as Handle ) as Boolean
	var pending = __Get( channel, __ChannelPendingReceivers )
	if __Get( channel, __ChannelWaitingReceivers ) <= pending or __ChannelQueued( channel ) <= pending then
		return false
	endif
	__Put( channel, __ChannelPendingReceivers, pending + 1 )
	return true
endfunction

unsafe function __ClaimSenderWake( channel as Handle ) as Boolean
	var pending = __Get( channel, __ChannelPendingSenders )
	if __Get( channel, __ChannelWaitingSenders ) <= pending or __Get( channel, __ChannelCapacity ) - __ChannelQueued( channel ) <= pending then
		return false
	endif
	__Put( channel, __ChannelPendingSenders, pending + 1 )
	return true
endfunction

unsafe function __WaitingCount( channel as Handle, offset as Int64 ) as Int64
	return __AtomicLoadAt( Int64, __At( channel, offset ), __LoadOrder.seq_cst )
endfunction

unsafe function __WakeOneReceiver( channel as Handle )
	if __WaitingCount( channel, __ChannelWaitingReceivers ) > 0 then
		__Lock( __At( channel, __ChannelMutex ) )
		var notify = __ClaimReceiverWake( channel )
		__Unlock( __At( channel, __ChannelMutex ) )
		if notify then
			__ConditionSignal( __At( channel, __ChannelReceiveCondition ) )
		endif
	endif
endfunction

unsafe function __WakeOneSender( channel as Handle )
	if __WaitingCount( channel, __ChannelWaitingSenders ) > 0 then
		__Lock( __At( channel, __ChannelMutex ) )
		var notify = __ClaimSenderWake( channel )
		__Unlock( __At( channel, __ChannelMutex ) )
		if notify then
			__ConditionSignal( __At( channel, __ChannelSendCondition ) )
		endif
	endif
endfunction

' After a value is sent or received.  The other side has something to do, and so
' can the next on the same side: one that finished before the oldest woke a
' waiter that found nothing
unsafe function __AfterSend( channel as Handle )
	__WakeOneReceiver( channel )
	if __WaitingCount( channel, __ChannelWaitingSenders ) > 0 and __ChannelHasSpace( channel ) then
		__WakeOneSender( channel )
	endif
endfunction

unsafe function __AfterReceive( channel as Handle )
	__WakeOneSender( channel )
	if __WaitingCount( channel, __ChannelWaitingReceivers ) > 0 and __ChannelHasItem( channel ) then
		__WakeOneReceiver( channel )
	endif
endfunction

' Fills a waiter for a channel, whose own conditions wake it, and puts it in the
' scheduler's list
unsafe function __RegisterWaiter( waiter as Handle )
	var runtime = __Runtime( )
	__Lock( __At( runtime, __SchedulerMutex ) )
	__LinkWaiter( runtime, waiter )
	__CheckLocked( runtime )
	__Unlock( __At( runtime, __SchedulerMutex ) )
endfunction

unsafe function __UnregisterWaiter( waiter as Handle )
	var runtime = __Runtime( )
	__Lock( __At( runtime, __SchedulerMutex ) )
	__UnlinkWaiter( runtime, waiter )
	__Unlock( __At( runtime, __SchedulerMutex ) )
endfunction

' Ends a wake that was claimed for a thread that has now looked
unsafe function __TakePending( channel as Handle, offset as Int64 )
	var pending = __Get( channel, offset )
	if pending > 0 then
		__Put( channel, offset, pending - 1 )
	endif
endfunction

' Waits for room, then copies the value at item in.  time is a time of the
' steady clock, or with is_duration how long from now, so that the clock is only
' read when it has to wait.  When it gives anything but done, the value is still
' the caller's
unsafe function __SendBytes( channel as Handle, item as Handle, cancellation as Handle, time as Int64, is_duration as Boolean ) as Int64
	var token = __GetHandle( __TaskTokenWord( ), 0 )
	if __TokenIsCancelled( token ) or __TokenIsCancelled( cancellation ) then
		return __ChannelCancelled
	endif
	var status = __TryEnqueue( channel, item )
	if status = __ChannelDone then
		__AfterSend( channel )
		return __ChannelDone
	elseif status = __ChannelClosed then
		return __ChannelClosed
	endif
	var deadline = time
	if is_duration then
		if time <= 0 then
			return __ChannelTimedOut
		endif
		deadline = __TimeAfter( time )
	elseif time = 0 or ( time <> __Never and __Now( ) >= time ) then
		return __ChannelTimedOut
	endif
	' A short spin before blocking, when no other senders are queued
	if __Get( channel, __ChannelWaitingSenders ) = 0 then
		for spin = 0 to 64
			__Pause( )
			if __TokenIsCancelled( token ) or __TokenIsCancelled( cancellation ) then
				return __ChannelCancelled
			endif
			status = __TryEnqueue( channel, item )
			if status = __ChannelDone then
				__AfterSend( channel )
				return __ChannelDone
			elseif status = __ChannelClosed then
				return __ChannelClosed
			endif
		next
	endif
	var memory as Int64[const __WaiterWords]
	var waiter = std.sys.handle_to( memory )
	__WaiterFill( waiter, channel, token, cancellation, __WaitToSend, deadline <> __Never )
	__BeginBlocked( )
	__RegisterWaiter( waiter )
	var active = __At( waiter, __WaiterActive )
	var result = -1
	var mutex = __At( channel, __ChannelMutex )
	__Lock( mutex )
	_ = __AtomicFetchAddAt( __At( channel, __ChannelWaitingSenders ), 1, __MemoryOrder.seq_cst )
	while result < 0
		if __TokenIsCancelled( token ) or __TokenIsCancelled( cancellation ) then
			result = __ChannelCancelled
		elseif __Get( channel, __ChannelReceivers ) = 0 then
			result = __ChannelClosed
		elseif __ChannelHasSpace( channel ) then
			__AtomicStoreAt( active, 0, __StoreOrder.release )
			status = __TryEnqueue( channel, item )
			if status <> __ChannelFull then
				result = status
			else
				__AtomicStoreAt( active, 1, __StoreOrder.release )
				__Unlock( mutex )
				__CheckForDeadlock( )
				__Lock( mutex )
				__TakePending( channel, __ChannelPendingSenders )
			endif
		elseif deadline <> __Never and __Now( ) >= deadline then
			result = __ChannelTimedOut
		else
			__ConditionWait( __At( channel, __ChannelSendCondition ), mutex, __Earliest( deadline, token, cancellation ) )
			__TakePending( channel, __ChannelPendingSenders )
		endif
	wend
	__AtomicStoreAt( active, 0, __StoreOrder.release )
	var remaining = __AddWord( channel, __ChannelWaitingSenders, -1 ) - 1
	var wake_receiver = false
	if result = __ChannelDone then
		wake_receiver = __ClaimReceiverWake( channel )
	endif
	var hand_on = false
	if result <> __ChannelClosed and remaining > 0 and __ChannelHasSpace( channel ) then
		hand_on = __ClaimSenderWake( channel )
	endif
	__Unlock( mutex )
	if wake_receiver then
		__ConditionSignal( __At( channel, __ChannelReceiveCondition ) )
	endif
	if hand_on then
		__ConditionSignal( __At( channel, __ChannelSendCondition ) )
	endif
	__UnregisterWaiter( waiter )
	__EndBlocked( )
	return result
endfunction

' Waits for a value, then moves it to into.  closed when there is none and can be
' no more
unsafe function __ReceiveBytes( channel as Handle, into as Handle, cancellation as Handle, time as Int64, is_duration as Boolean ) as Int64
	var token = __GetHandle( __TaskTokenWord( ), 0 )
	if __TokenIsCancelled( token ) or __TokenIsCancelled( cancellation ) then
		return __ChannelCancelled
	endif
	if __TryDequeue( channel, into ) then
		__AfterReceive( channel )
		return __ChannelDone
	endif
	if __Get( channel, __ChannelSenders ) = 0 then
		if __TryDequeue( channel, into ) then
			__AfterReceive( channel )
			return __ChannelDone
		endif
		return __ChannelClosed
	endif
	var deadline = time
	if is_duration then
		if time <= 0 then
			return __ChannelTimedOut
		endif
		deadline = __TimeAfter( time )
	elseif time = 0 or ( time <> __Never and __Now( ) >= time ) then
		return __ChannelTimedOut
	endif
	' A short spin before blocking, when no other receivers are queued
	if __Get( channel, __ChannelWaitingReceivers ) = 0 then
		for spin = 0 to 64
			__Pause( )
			if __TokenIsCancelled( token ) or __TokenIsCancelled( cancellation ) then
				return __ChannelCancelled
			endif
			if __TryDequeue( channel, into ) then
				__AfterReceive( channel )
				return __ChannelDone
			endif
			if __Get( channel, __ChannelSenders ) = 0 then
				if __TryDequeue( channel, into ) then
					__AfterReceive( channel )
					return __ChannelDone
				endif
				return __ChannelClosed
			endif
		next
	endif
	var memory as Int64[const __WaiterWords]
	var waiter = std.sys.handle_to( memory )
	__WaiterFill( waiter, channel, token, cancellation, __WaitToReceive, deadline <> __Never )
	__BeginBlocked( )
	__RegisterWaiter( waiter )
	var active = __At( waiter, __WaiterActive )
	var result = -1
	var mutex = __At( channel, __ChannelMutex )
	__Lock( mutex )
	_ = __AtomicFetchAddAt( __At( channel, __ChannelWaitingReceivers ), 1, __MemoryOrder.seq_cst )
	while result < 0
		if __TokenIsCancelled( token ) or __TokenIsCancelled( cancellation ) then
			result = __ChannelCancelled
		elseif __ChannelHasItem( channel ) then
			__AtomicStoreAt( active, 0, __StoreOrder.release )
			if __TryDequeue( channel, into ) then
				result = __ChannelDone
			else
				__AtomicStoreAt( active, 1, __StoreOrder.release )
				__Unlock( mutex )
				__CheckForDeadlock( )
				__Lock( mutex )
				__TakePending( channel, __ChannelPendingReceivers )
			endif
		elseif __Get( channel, __ChannelSenders ) = 0 then
			__AtomicStoreAt( active, 0, __StoreOrder.release )
			if __TryDequeue( channel, into ) then
				result = __ChannelDone
			else
				result = __ChannelClosed
			endif
		elseif deadline <> __Never and __Now( ) >= deadline then
			result = __ChannelTimedOut
		else
			__ConditionWait( __At( channel, __ChannelReceiveCondition ), mutex, __Earliest( deadline, token, cancellation ) )
			__TakePending( channel, __ChannelPendingReceivers )
		endif
	wend
	__AtomicStoreAt( active, 0, __StoreOrder.release )
	var remaining = __AddWord( channel, __ChannelWaitingReceivers, -1 ) - 1
	var wake_sender = false
	if result = __ChannelDone then
		wake_sender = __ClaimSenderWake( channel )
	endif
	var hand_on = false
	if result <> __ChannelClosed and remaining > 0 and __ChannelHasItem( channel ) then
		hand_on = __ClaimReceiverWake( channel )
	endif
	__Unlock( mutex )
	if wake_sender then
		__ConditionSignal( __At( channel, __ChannelSendCondition ) )
	endif
	if hand_on then
		__ConditionSignal( __At( channel, __ChannelReceiveCondition ) )
	endif
	__UnregisterWaiter( waiter )
	__EndBlocked( )
	return result
endfunction

unsafe function __ChannelSendBytes( channel as Handle, from as Handle, token as Handle, time as Int64 ) as Int64
	return __SendBytes( channel, from, token, time, false )
endfunction

unsafe function __ChannelSendBytesFor( channel as Handle, from as Handle, token as Handle, duration as Int64 ) as Int64
	return __SendBytes( channel, from, token, duration, true )
endfunction

unsafe function __ChannelReceiveBytes( channel as Handle, into as Handle, token as Handle, time as Int64 ) as Int64
	return __ReceiveBytes( channel, into, token, time, false )
endfunction

unsafe function __ChannelReceiveBytesFor( channel as Handle, into as Handle, token as Handle, duration as Int64 ) as Int64
	return __ReceiveBytes( channel, into, token, duration, true )
endfunction

' Whether no Receiver is left
unsafe function __ChannelSenderIsClosed( channel as Handle ) as Boolean
	return __Get( channel, __ChannelReceivers ) = 0
endfunction

' Whether no Sender is left, and nothing is left to receive
unsafe function __ChannelReceiverIsClosed( channel as Handle ) as Boolean
	return __Get( channel, __ChannelSenders ) = 0 and __ChannelQueued( channel ) = 0
endfunction

' A copy of a Sender
unsafe function __ChannelRetainSender( channel as Handle )
	_ = __AtomicFetchAddAt( __At( channel, __ChannelSenders ), 1, __MemoryOrder.relaxed )
	_ = __AtomicFetchAddAt( __At( channel, __ChannelReferences ), 1, __MemoryOrder.relaxed )
endfunction

' A copy of a Receiver
unsafe function __ChannelRetainReceiver( channel as Handle )
	_ = __AtomicFetchAddAt( __At( channel, __ChannelReceivers ), 1, __MemoryOrder.relaxed )
	_ = __AtomicFetchAddAt( __At( channel, __ChannelReferences ), 1, __MemoryOrder.relaxed )
endfunction

' A Sender is closed or destroyed
unsafe function __ChannelReleaseSender( channel as Handle )
	if __AtomicFetchSubAt( __At( channel, __ChannelSenders ), 1, __MemoryOrder.seq_cst ) = 1 then
		__Lock( __At( channel, __ChannelMutex ) )
		var has_waiters = __Get( channel, __ChannelWaitingReceivers ) > 0
		__Unlock( __At( channel, __ChannelMutex ) )
		if has_waiters then
			__ConditionBroadcast( __At( channel, __ChannelReceiveCondition ) )
		endif
	endif
	if __AddWord( channel, __ChannelReferences, -1 ) = 1 then
		__ChannelDestroy( channel )
	endif
endfunction

' A Receiver is closed or destroyed.  True when it was the last: the caller then
' takes what is left with __ChannelDiscardBytes, to destroy it, and calls
' __ChannelFree
unsafe function __ChannelReleaseReceiver( channel as Handle ) as Boolean
	if __AtomicFetchSubAt( __At( channel, __ChannelReceivers ), 1, __MemoryOrder.seq_cst ) = 1 then
		_ = __AtomicFetchOrAt( __At( channel, __ChannelEnqueue ), __ChannelClosedBit, __MemoryOrder.seq_cst )
		__Lock( __At( channel, __ChannelMutex ) )
		var has_waiters = __Get( channel, __ChannelWaitingSenders ) > 0
		__Unlock( __At( channel, __ChannelMutex ) )
		if has_waiters then
			__ConditionBroadcast( __At( channel, __ChannelSendCondition ) )
		endif
		return true
	endif
	' The last Receiver can have gone, and freed its reference, since
	if __AddWord( channel, __ChannelReferences, -1 ) = 1 then
		__ChannelDestroy( channel )
	endif
	return false
endfunction

' Moves a value that no Receiver is left for to into, or gives false
unsafe function __ChannelDiscardBytes( channel as Handle, into as Handle ) as Boolean
	var filled = __Get( channel, __ChannelEnqueue )
	filled = filled - ( filled & __ChannelClosedBit )
	var position = __Get( channel, __ChannelDequeue )
	if position >= filled then
		return false
	endif
	var index = __SlotIndex( channel, position )
	var sequence = __Sequence( channel, index )
	' Waits for a sender that committed before the close to finish its copy
	while __AtomicLoadAt( Int64, sequence, __LoadOrder.acquire ) <> position * 2 + 1
		__Pause( )
	wend
	__CopySlot( channel, into, __ChannelSlot( channel, index ) )
	__AtomicStoreAt( sequence, ( position + __Get( channel, __ChannelCapacity ) ) * 2, __StoreOrder.release )
	__Put( channel, __ChannelDequeue, position + 1 )
	return true
endfunction

' What the last Receiver calls when it has destroyed what was left
unsafe function __ChannelFree( channel as Handle )
	if __AddWord( channel, __ChannelReferences, -1 ) = 1 then
		__ChannelDestroy( channel )
	endif
endfunction

' The waits for tasks and channels under std.task and std.channel: the deadlock
' check, what ends a wait, and channels.  It calls what is under the classes,
' as they do not give all of it, so it needs --allow-reserved.
'
' Takes the name of a case, and prints ok when it passes.  A case that has to be
' a deadlock passes when one is reported and the program stops.
'
' A Handle is not given to a task, so tasks get the address of a channel

import std.task
import std.channel
import std.time
import std.task_runtime

' What a channel operation gives
const done = 0
const closed = 1
const cancelled = 2
const timed_out = 3

const short_time = 50000000

declare function processor_time lib "c" alias "clock" ( ) as Int64
declare function usleep lib "c" ( microseconds as UInt32 ) as Int32
declare function exit_thread_later lib "c" alias "pthread_join" ( thread as Handle, result as Handle ) as Int32

function check( passed as Boolean, what as String )
	std.ensure( passed, what )
endfunction

unsafe function no_token( ) as Handle
	return __AddressHandle( 0 )
endfunction

unsafe function sleep_a_while( )
	__TokenSleep( no_token( ), short_time )
endfunction

unsafe function new_channel( capacity as Int64 ) as Int64
	var channel = __ChannelAllocate( capacity, 8, 8 )
	check( not std.is_null( channel ), "a channel" )
	return std.sys.address( channel )
endfunction

unsafe function send( channel as Int64, value as Int64, time as Int64 = __Never, token as Int64 = 0 ) as Int64
	var item as Int64[const 1]
	item[0] = value
	return __ChannelSendBytes( __AddressHandle( channel ), std.sys.handle_to( item ), __AddressHandle( token ), time )
endfunction

' Sends without looking at whether it is cancelled
unsafe function put( channel as Int64, value as Int64 )
	var item as Int64[const 1]
	item[0] = value
	check( __TryEnqueue( __AddressHandle( channel ), std.sys.handle_to( item ) ) = done, "room" )
endfunction

' Gives the status, and the value when it is done
unsafe function receive( channel as Int64, value as Int64 mutable, time as Int64 = __Never, token as Int64 = 0 ) as Int64
	var item as Int64[const 1]
	item[0] = value
	var status = __ChannelReceiveBytes( __AddressHandle( channel ), std.sys.handle_to( item ), __AddressHandle( token ), time )
	value = item[0]
	return status
endfunction

unsafe function send_for( channel as Int64, value as Int64, duration as Int64 ) as Int64
	var item as Int64[const 1]
	item[0] = value
	return __ChannelSendBytesFor( __AddressHandle( channel ), std.sys.handle_to( item ), no_token( ), duration )
endfunction

unsafe function receive_for( channel as Int64, value as Int64 mutable, duration as Int64 ) as Int64
	var item as Int64[const 1]
	item[0] = value
	var status = __ChannelReceiveBytesFor( __AddressHandle( channel ), std.sys.handle_to( item ), no_token( ), duration )
	value = item[0]
	return status
endfunction

unsafe function sender_is_closed( channel as Int64 ) as Boolean
	return __ChannelSenderIsClosed( __AddressHandle( channel ) )
endfunction

unsafe function release_sender( channel as Int64 )
	__ChannelReleaseSender( __AddressHandle( channel ) )
endfunction

' As the library does it, giving what was left
unsafe function release_receiver( channel as Int64 ) as Int64[]
	var result as Int64[]
	var handle = __AddressHandle( channel )
	if __ChannelReleaseReceiver( handle ) then
		var item as Int64[const 1]
		while __ChannelDiscardBytes( handle, std.sys.handle_to( item ) )
			result.append( item[0] )
		wend
		__ChannelFree( handle )
	endif
	return result
endfunction

' Closes both ends of a channel that a case only used to wait
unsafe function close_channel( channel as Int64 )
	release_sender( channel )
	_ = release_receiver( channel )
endfunction

' Waits for something to be sent, which is what most of the cases wait for
unsafe function await( channel as Int64 )
	var value = 0
	_ = receive( channel, value )
endfunction

unsafe function waiting( channel as Int64, offset as Int64 ) as Int64
	return __Get( __AddressHandle( channel ), offset )
endfunction

unsafe function yield_until_waiting( channel as Int64, offset as Int64, count as Int64 )
	while waiting( channel, offset ) < count
		_ = usleep( 10 as UInt32 )
	wend
endfunction

' More tasks that receive than there are threads
unsafe function start_blocked_tasks( channel as Int64, tasks as std.Task( of Int64 )[] mutable )
	for n = 0 to 3 * __TaskThreads( )
		tasks.append( std.task.run( function( ) as Int64
			await( channel )
			return 0
		endfunction ) )
	next
endfunction

unsafe function join_all( tasks as std.Task( of Int64 )[] mutable )
	while tasks.size( ) > 0
		_ = std.task.wait( tasks.pop( ) )
	wend
endfunction

' ----------------------------------------------------------------------------
' Deadlocks
' ----------------------------------------------------------------------------

unsafe function main_alone( )
	await( new_channel( 1 ) )
endfunction

unsafe function task_blocked( )
	var channel = new_channel( 1 )
	_ = std.task.wait( std.task.run( function( ) as Int64
		await( channel )
		return 0
	endfunction ) )
endfunction

unsafe function many_blocked( )
	var tasks as std.Task( of Int64 )[]
	start_blocked_tasks( new_channel( 1 ), tasks )
	join_all( tasks )
endfunction

unsafe function detached_blocked( )
	var channel = new_channel( 1 )
	var task = std.task.run( function( ) as Int64
		await( channel )
		return 0
	endfunction )
	task.__Detach( )
	await( channel )
endfunction

' Main waits for a consumer while it still holds the Sender
unsafe function channel_consumer_blocked( )
	task_blocked( )
endfunction

' Nothing receives from a full channel
unsafe function channel_sender_blocked( )
	var channel = new_channel( 1 )
	_ = send( channel, 1 )
	_ = send( channel, 2 )
endfunction

' Two tasks that each receive from the other before they send
unsafe function channels_crossed_blocked( )
	var first = new_channel( 1 )
	var second = new_channel( 1 )
	var a = std.task.run( function( ) as Int64
		var value = 0
		_ = receive( first, value )
		_ = send( second, value )
		return 0
	endfunction )
	var b = std.task.run( function( ) as Int64
		var value = 0
		_ = receive( second, value )
		_ = send( first, value )
		return 0
	endfunction )
	_ = std.task.wait( a )
	_ = std.task.wait( b )
endfunction

' ----------------------------------------------------------------------------
' Not deadlocks
' ----------------------------------------------------------------------------

' The task that wakes the others is queued behind them
unsafe function queued_task_wakes( )
	var channel = new_channel( 1 )
	var tasks as std.Task( of Int64 )[]
	start_blocked_tasks( channel, tasks )
	var blocked = tasks.size( )
	tasks.append( std.task.run( function( ) as Int64
		sleep_a_while( )
		for n = 0 to blocked
			_ = send( channel, n )
		next
		return 0
	endfunction ) )
	join_all( tasks )
	close_channel( channel )
endfunction

' Main waits at once for a task given to an idle thread, which has not woken for
' it yet
unsafe function queued_task_counts( )
	var channel = new_channel( 1 )
	for n = 0 to 200
		var task = std.task.run( function( ) as Int64
			return send( channel, 1 )
		endfunction )
		var value = 0
		check( receive( channel, value ) = done, "received" )
		_ = std.task.wait( task )
		' Lets the thread go idle again
		_ = usleep( 200 as UInt32 )
	next
	close_channel( channel )
endfunction

unsafe function time_limit( )
	var value = 0
	var channel = new_channel( 1 )
	check( receive( channel, value, __TimeAfter( short_time ) ) = timed_out, "timed out" )
	close_channel( channel )
endfunction

unsafe function token_deadline( )
	var token = __TokenNew( no_token( ) )
	__TokenCancelAt( token, __TimeAfter( short_time ) )
	var value = 0
	var channel = new_channel( 1 )
	check( receive( channel, value, __Never, std.sys.address( token ) ) = cancelled, "cancelled" )
	close_channel( channel )
	__TokenRelease( token )
endfunction

unsafe function cancel_later( argument as Handle ) as Handle
	_ = usleep( 50000 as UInt32 )
	__TokenCancelAt( argument, 0 )
	return argument
endfunction

' As a signal cancels a token, from a thread the check does not count
unsafe function cancelled_from_outside( )
	var token = __TokenNew( no_token( ) )
	__CancelledExternally( token )
	var child = __TokenNew( token )
	var thread = __AddressHandle( 0 )
	check( std.platform.posix.pthread_create( thread, __AddressHandle( 0 ), cancel_later, token ) = 0 as Int32, "a thread" )
	var value = 0
	var channel = new_channel( 1 )
	check( receive( channel, value, __Never, std.sys.address( child ) ) = cancelled, "cancelled" )
	close_channel( channel )
	_ = exit_thread_later( thread, __AddressHandle( 0 ) )
	__TokenRelease( child )
	__TokenRelease( token )
endfunction

' Dropping a task ends its wait for a channel, which watches its token
unsafe function drop_cancels_wait( )
	var channel = new_channel( 1 )
	var started = new_channel( 1 )
	var ended = new_channel( 1 )
	for n = 0 to 200
		scope
			var task = std.task.run( function( ) as Int64
				_ = send( started, 1 )
				var value = 0
				var status = receive( channel, value )
				' Not with send( ), which the cancelled task would not do
				put( ended, status )
				return 0
			endfunction )
			var value = 0
			check( receive( started, value ) = done, "started" )
			_ = task
		endscope
		var status = 0
		check( receive( ended, status, 0 ) = done, "ended" )
		check( status = cancelled, "cancelled" )
	next
	close_channel( channel )
	close_channel( started )
	close_channel( ended )
endfunction

' A task that the waiting thread runs has its own token while it does, and the
' one before is back after
unsafe function inline_task_token( )
	var work = __Maybe( of cancel_token_probe )( )
	var found = new_channel( 1 )
	work.value = cancel_token_probe( found )
	var task = __TaskNew( work )
	var token = __TokenNew( no_token( ) )
	__TaskSetToken( task, token )
	__TaskWait( task )
	var inner = 0
	check( receive( found, inner, 0 ) = done, "ran" )
	check( inner = std.sys.address( token ), "its own token" )
	check( __Get( __TaskTokenWord( ), 0 ) = 0, "none after" )
	__TaskFree( task )
	__TokenRelease( token )
	close_channel( found )
endfunction

class cancel_token_probe
	private var found as Int64

	function cancel_token_probe( found as Int64 )
		self.found = found
	endfunction

	unsafe operator ( )( ) as Int64
		_ = send( found, __Get( __TaskTokenWord( ), 0 ) )
		return 0
	endoperator
endclass

' Order is kept as the ring goes round, and after the last Sender what is there
' is still received
unsafe function channel_order( )
	var channel = new_channel( 3 )
	var producer = std.task.run( function( ) as Int64
		for n = 0 to 100
			check( send( channel, n ) = done, "sent" )
		next
		release_sender( channel )
		return 0
	endfunction )
	var value = 0
	for n = 0 to 100
		check( receive( channel, value ) = done, "received" )
		check( value = n, "in order" )
	next
	check( receive( channel, value ) = closed, "closed" )
	check( __ChannelReceiverIsClosed( __AddressHandle( channel ) ), "receiver is closed" )
	_ = std.task.wait( producer )
	check( release_receiver( channel ).size( ) = 0, "nothing left" )
endfunction

' A sender that waits is woken when the last Receiver goes, which gets what was
' not received
unsafe function channel_no_receivers( )
	var channel = new_channel( 2 )
	__ChannelRetainReceiver( __AddressHandle( channel ) )
	check( send( channel, 1 ) = done, "sent 1" )
	check( send( channel, 2 ) = done, "sent 2" )
	var producer = std.task.run( function( ) as Int64
		check( send( channel, 3 ) = closed, "closed" )
		check( sender_is_closed( channel ), "sender is closed" )
		release_sender( channel )
		return 0
	endfunction )
	check( release_receiver( channel ).size( ) = 0, "not the last" )
	check( not __ChannelSenderIsClosed( __AddressHandle( channel ) ), "still open" )
	var left = release_receiver( channel )
	check( left.size( ) = 2 and left[0] = 1 and left[1] = 2, "what was left" )
	_ = std.task.wait( producer )
endfunction

unsafe function channel_copied_senders( )
	var channel = new_channel( 4 )
	__ChannelRetainSender( __AddressHandle( channel ) )
	release_sender( channel )
	var value = 0
	check( receive( channel, value, 0 ) = timed_out, "empty" )
	check( not __ChannelReceiverIsClosed( __AddressHandle( channel ) ), "open" )
	check( send( channel, 7 ) = done, "sent" )
	release_sender( channel )
	' Closed, but not until what is there is received
	check( not __ChannelReceiverIsClosed( __AddressHandle( channel ) ), "not yet closed" )
	check( receive( channel, value, 0 ) = done and value = 7, "received" )
	check( receive( channel, value, 0 ) = closed, "closed" )
	check( release_receiver( channel ).size( ) = 0, "nothing left" )
endfunction

unsafe function channel_time_limits( )
	var channel = new_channel( 1 )
	var value = 0
	check( receive( channel, value, __TimeAfter( short_time ) ) = timed_out, "1" )
	' With no time, one that can be done still is
	check( send( channel, 1, 0 ) = done, "2" )
	check( send( channel, 2, 0 ) = timed_out, "3" )
	check( send( channel, 2, __TimeAfter( short_time ) ) = timed_out, "4" )
	check( receive( channel, value, 0 ) = done and value = 1, "5" )
	' With a duration, where the clock is only read when it has to wait
	check( receive_for( channel, value, 0 ) = timed_out, "6" )
	check( receive_for( channel, value, -10 ) = timed_out, "7" )
	check( receive_for( channel, value, short_time ) = timed_out, "8" )
	check( send_for( channel, 42, 0 ) = done, "9" )
	check( send_for( channel, 42, -10 ) = timed_out, "10" )
	check( send_for( channel, 42, short_time ) = timed_out, "11" )
	check( receive_for( channel, value, short_time ) = done and value = 42, "12" )
	release_sender( channel )
	_ = release_receiver( channel )
endfunction

' A cancelled operation does nothing, also when it could be done
unsafe function channel_cancelled( )
	var channel = new_channel( 2 )
	var token = __TokenNew( no_token( ) )
	var at = std.sys.address( token )
	check( send( channel, 1 ) = done, "sent" )
	__TokenCancelAt( token, 0 )
	var value = 0
	check( send( channel, 2, __Never, at ) = cancelled, "send" )
	check( receive( channel, value, __Never, at ) = cancelled, "receive" )
	release_sender( channel )
	var left = release_receiver( channel )
	check( left.size( ) = 1 and left[0] = 1, "what was left" )
	__TokenRelease( token )
endfunction

unsafe function channel_drop_cancels( )
	drop_cancels_wait( )
endfunction

' More producers and consumers than threads, and fewer slots than either.  Each
' value is received once
unsafe function channel_many( )
	const each = 200
	var workers = 2 * __TaskThreads( )
	var channel = new_channel( 2 )
	var consumers as std.Task( of Int64 )[]
	var producers as std.Task( of Int64 )[]
	for n = 0 to workers
		__ChannelRetainSender( __AddressHandle( channel ) )
		__ChannelRetainReceiver( __AddressHandle( channel ) )
		consumers.append( std.task.run( function( ) as Int64
			var total = 0
			var value = 0
			while receive( channel, value ) = done
				total = total + value
			wend
			_ = release_receiver( channel )
			return total
		endfunction ) )
		producers.append( std.task.run( function( ) as Int64
			for v = 1 to each + 1
				check( send( channel, v ) = done, "sent" )
			next
			release_sender( channel )
			return 0
		endfunction ) )
	next
	release_sender( channel )
	join_all( producers )
	var total = 0
	while consumers.size( ) > 0
		total = total + std.task.wait( consumers.pop( ) )
	wend
	check( total = workers * each * ( each + 1 ) / 2, "each once" )
	check( release_receiver( channel ).size( ) = 0, "nothing left" )
endfunction

' Slots as large and as aligned as an inline value can be
unsafe function channel_large_slots( )
	var channel = __ChannelAllocate( 3, 256, 16 )
	check( not std.is_null( channel ), "a channel" )
	for round = 0 to 4
		var sent as Int64[const 32]
		var got as Int64[const 32]
		for i = 0 to 32
			sent[i] = round * 100 + i
		next
		check( __ChannelSendBytes( channel, std.sys.handle_to( sent ), no_token( ), 0 ) = done, "sent" )
		check( __ChannelReceiveBytes( channel, std.sys.handle_to( got ), no_token( ), 0 ) = done, "received" )
		for i = 0 to 32
			check( got[i] = sent[i], "the same bytes" )
		next
	next
	__ChannelReleaseSender( channel )
	_ = release_receiver( std.sys.address( channel ) )
	check( std.is_null( __ChannelAllocate( __Never / 2, 8, 8 ) ), "too large" )
	check( std.is_null( __ChannelAllocate( 0, 8, 8 ) ), "no capacity" )
endfunction

' The one that was woken for a value or a slot can be cancelled before it looks,
' and the next has to be woken for it.

' Waits a while for tasks to say they are done, as waiting for the task would
' run it here, and a lost wake up has to fail, not hang
unsafe function finished_in_time( finished as Int64, count as Int64 ) as Boolean
	var deadline = __TimeAfter( 100 * short_time )
	var value = 0
	for n = 0 to count
		if receive( finished, value, deadline ) <> done then
			return false
		endif
	next
	return true
endfunction

unsafe function channel_woken_receiver_cancelled( )
	' Both receivers have to wait at once, which needs two threads
	if __TaskThreads( ) < 2 then
		return
	endif
	var channel = new_channel( 1 )
	var finished = new_channel( 1 )
	var token = __TokenNew( no_token( ) )
	var at = std.sys.address( token )
	var first = std.task.run( function( ) as Int64
		var value = 0
		check( receive( channel, value, __Never, at ) = cancelled, "first" )
		return 0
	endfunction )
	yield_until_waiting( channel, __ChannelWaitingReceivers, 1 )
	var second = std.task.run( function( ) as Int64
		var value = 0
		check( receive( channel, value ) = done and value = 5, "second" )
		_ = send( finished, 1 )
		return 0
	endfunction )
	yield_until_waiting( channel, __ChannelWaitingReceivers, 2 )
	' Gives them something to do, and cancels the first, before either can look
	var handle = __AddressHandle( channel )
	__Lock( __At( handle, __ChannelMutex ) )
	__Put( token, __TokenCancelled, 0 )
	var item as Int64[const 1]
	item[0] = 5
	check( __TryEnqueue( handle, std.sys.handle_to( item ) ) = done, "room" )
	__ConditionSignal( __At( handle, __ChannelReceiveCondition ) )
	__Unlock( __At( handle, __ChannelMutex ) )
	check( finished_in_time( finished, 1 ), "the second was woken" )
	' If the second was woken first, the first still sleeps
	__TokenCancelAt( token, 0 )
	_ = std.task.wait( first )
	_ = std.task.wait( second )
	__TokenRelease( token )
	release_sender( channel )
	check( release_receiver( channel ).size( ) = 0, "nothing left" )
	close_channel( finished )
endfunction

unsafe function channel_woken_sender_cancelled( )
	if __TaskThreads( ) < 2 then
		return
	endif
	var channel = new_channel( 1 )
	var finished = new_channel( 1 )
	var token = __TokenNew( no_token( ) )
	var at = std.sys.address( token )
	check( send( channel, 1 ) = done, "sent" )
	var first = std.task.run( function( ) as Int64
		check( send( channel, 2, __Never, at ) = cancelled, "first" )
		return 0
	endfunction )
	yield_until_waiting( channel, __ChannelWaitingSenders, 1 )
	var second = std.task.run( function( ) as Int64
		check( send( channel, 3 ) = done, "second" )
		_ = send( finished, 1 )
		return 0
	endfunction )
	yield_until_waiting( channel, __ChannelWaitingSenders, 2 )
	var handle = __AddressHandle( channel )
	__Lock( __At( handle, __ChannelMutex ) )
	__Put( token, __TokenCancelled, 0 )
	var item as Int64[const 1]
	check( __TryDequeue( handle, std.sys.handle_to( item ) ), "a value" )
	__ConditionSignal( __At( handle, __ChannelSendCondition ) )
	__Unlock( __At( handle, __ChannelMutex ) )
	check( finished_in_time( finished, 1 ), "the second was woken" )
	__TokenCancelAt( token, 0 )
	_ = std.task.wait( first )
	_ = std.task.wait( second )
	__TokenRelease( token )
	release_sender( channel )
	var left = release_receiver( channel )
	check( left.size( ) = 1 and left[0] = 3, "what was left" )
	close_channel( finished )
endfunction

' A position is claimed before its value is copied, so a later one can be ready
' first.  Those that wait have to sleep until the oldest is, and then all of them
' that can go on have to be woken

' The processor time, in milliseconds, the program uses while this thread sleeps
unsafe function busy_time_while_asleep( ) as Int64
	var before = processor_time( )
	_ = usleep( 200000 as UInt32 )
	return ( processor_time( ) - before ) / 1000
endfunction

unsafe function channel_unpublished_value( )
	if __TaskThreads( ) < 2 then
		return
	endif
	var channel = new_channel( 4 )
	var finished = new_channel( 2 )
	var tasks as std.Task( of Int64 )[]
	for n = 0 to 2
		tasks.append( std.task.run( function( ) as Int64
			var value = 0
			check( receive( channel, value ) = done, "received" )
			_ = send( finished, 1 )
			return 0
		endfunction ) )
	next
	yield_until_waiting( channel, __ChannelWaitingReceivers, 2 )
	var handle = __AddressHandle( channel )
	' The first Sender claims a position, the second sends a whole value
	_ = __AtomicFetchAddAt( __At( handle, __ChannelEnqueue ), 1, __MemoryOrder.seq_cst )
	check( send( channel, 2 ) = done, "sent" )
	check( busy_time_while_asleep( ) < 50, "they sleep" )
	' and now the first has copied its value
	__Put( __ChannelSlot( handle, 0 ), 0, 1 )
	__AtomicStoreAt( __Sequence( handle, 0 ), 1, __StoreOrder.seq_cst )
	__WakeOneReceiver( handle )
	check( finished_in_time( finished, 2 ), "both finish" )
	join_all( tasks )
	release_sender( channel )
	check( release_receiver( channel ).size( ) = 0, "nothing left" )
	close_channel( finished )
endfunction

unsafe function channel_unfreed_slot( )
	if __TaskThreads( ) < 2 then
		return
	endif
	var channel = new_channel( 2 )
	var finished = new_channel( 2 )
	check( send( channel, 1 ) = done, "sent 1" )
	check( send( channel, 2 ) = done, "sent 2" )
	var tasks as std.Task( of Int64 )[]
	for n = 0 to 2
		tasks.append( std.task.run( function( ) as Int64
			check( send( channel, 3 ) = done, "sent 3" )
			_ = send( finished, 1 )
			return 0
		endfunction ) )
	next
	yield_until_waiting( channel, __ChannelWaitingSenders, 2 )
	var handle = __AddressHandle( channel )
	' The first Receiver claims a value, the second receives a whole one
	_ = __AtomicFetchAddAt( __At( handle, __ChannelDequeue ), 1, __MemoryOrder.seq_cst )
	var value = 0
	check( receive( channel, value ) = done and value = 2, "received" )
	check( busy_time_while_asleep( ) < 50, "they sleep" )
	' and now the first has copied its value out
	__AtomicStoreAt( __Sequence( handle, 0 ), 4, __StoreOrder.seq_cst )
	__WakeOneSender( handle )
	check( finished_in_time( finished, 2 ), "both finish" )
	join_all( tasks )
	release_sender( channel )
	var left = release_receiver( channel )
	check( left.size( ) = 2 and left[0] = 3 and left[1] = 3, "what was left" )
	close_channel( finished )
endfunction

' Two Receivers released at once, with no Sender left, free the channel once.  A
' leak or a second free is for the sanitizers to see
unsafe function channel_receivers_released( )
	for n = 0 to 2000
		var channel = new_channel( 1 )
		__ChannelRetainReceiver( __AddressHandle( channel ) )
		release_sender( channel )
		var other = std.task.run( function( ) as Int64
			_ = release_receiver( channel )
			return 0
		endfunction )
		_ = release_receiver( channel )
		_ = std.task.wait( other )
	next
endfunction

unsafe function Main( args as String[] ) as Int32
	var name = ""
	if args.size( ) > 1 then
		name = args[1]
	endif
	if name = "main_alone" then
		main_alone( )
	elseif name = "task_blocked" then
		task_blocked( )
	elseif name = "many_blocked" then
		many_blocked( )
	elseif name = "detached_blocked" then
		detached_blocked( )
	elseif name = "channel_consumer_blocked" then
		channel_consumer_blocked( )
	elseif name = "channel_sender_blocked" then
		channel_sender_blocked( )
	elseif name = "channels_crossed_blocked" then
		channels_crossed_blocked( )
	elseif name = "queued_task_wakes" then
		queued_task_wakes( )
	elseif name = "queued_task_counts" then
		queued_task_counts( )
	elseif name = "time_limit" then
		time_limit( )
	elseif name = "token_deadline" then
		token_deadline( )
	elseif name = "cancelled_from_outside" then
		cancelled_from_outside( )
	elseif name = "drop_cancels_wait" then
		drop_cancels_wait( )
	elseif name = "inline_task_token" then
		inline_task_token( )
	elseif name = "channel_order" then
		channel_order( )
	elseif name = "channel_no_receivers" then
		channel_no_receivers( )
	elseif name = "channel_copied_senders" then
		channel_copied_senders( )
	elseif name = "channel_time_limits" then
		channel_time_limits( )
	elseif name = "channel_cancelled" then
		channel_cancelled( )
	elseif name = "channel_drop_cancels" then
		channel_drop_cancels( )
	elseif name = "channel_many" then
		channel_many( )
	elseif name = "channel_large_slots" then
		channel_large_slots( )
	elseif name = "channel_woken_receiver_cancelled" then
		channel_woken_receiver_cancelled( )
	elseif name = "channel_woken_sender_cancelled" then
		channel_woken_sender_cancelled( )
	elseif name = "channel_unpublished_value" then
		channel_unpublished_value( )
	elseif name = "channel_unfreed_slot" then
		channel_unfreed_slot( )
	elseif name = "channel_receivers_released" then
		channel_receivers_released( )
	else
		std.io.println( "failed: no such case" )
		return 1
	endif
	std.io.println( "ok" )
	return 0
endfunction

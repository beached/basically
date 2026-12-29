' import std.channel: queues that pass values between tasks while they run

import std.task
import std.task_runtime
import std.time

' A value goes in from, and comes out to, a __Maybe.  The compiler decides
' whether a slot holds the value, or where it is on the heap
' What depends on the type of a channel's values.  held is a __Maybe, and box
' is used for a value that is kept on the heap
declare function __ChannelLayout intrinsic "channel_layout" ( held mutable, size as Int64 mutable, align as Int64 mutable )
declare function __ChannelOffer intrinsic "channel_offer" ( held mutable, box as Handle mutable ) as Handle
declare function __ChannelOffered intrinsic "channel_offered" ( held mutable, box as Handle mutable, sent as Boolean )
declare function __ChannelSlot intrinsic "channel_slot" ( held mutable, box as Handle mutable ) as Handle
declare function __ChannelReceived intrinsic "channel_received" ( held mutable, box as Handle mutable, received as Boolean )
' In the C++ runtime until std.task_runtime has been tested:
' declare function __ChannelAllocate lib "basically_runtime" alias "basically_channel_new" ( capacity as Int64, size as Int64, align as Int64 ) as Handle
' declare function __ChannelSendBytes lib "basically_runtime" alias "basically_channel_send" ( channel as Handle, from as Handle, token as Handle, time as Int64 ) as Int64
' declare function __ChannelSendBytesFor lib "basically_runtime" alias "basically_channel_send_for" ( channel as Handle, from as Handle, token as Handle, duration as Int64 ) as Int64
' declare function __ChannelReceiveBytes lib "basically_runtime" alias "basically_channel_receive" ( channel as Handle, into as Handle, token as Handle, time as Int64 ) as Int64
' declare function __ChannelReceiveBytesFor lib "basically_runtime" alias "basically_channel_receive_for" ( channel as Handle, into as Handle, token as Handle, duration as Int64 ) as Int64
' declare function __ChannelDiscardBytes lib "basically_runtime" alias "basically_channel_discard" ( channel as Handle, into as Handle ) as Boolean
' declare function __ChannelFree lib "basically_runtime" alias "basically_channel_free" ( channel as Handle )
' declare function __ChannelRetainSender lib "basically_runtime" alias "basically_channel_retain_sender" ( channel as Handle )
' declare function __ChannelRetainReceiver lib "basically_runtime" alias "basically_channel_retain_receiver" ( channel as Handle )
' declare function __ChannelReleaseSender lib "basically_runtime" alias "basically_channel_release_sender" ( channel as Handle )
' declare function __ChannelReleaseReceiver lib "basically_runtime" alias "basically_channel_release_receiver" ( channel as Handle ) as Boolean
' declare function __ChannelSenderIsClosed lib "basically_runtime" alias "basically_channel_sender_is_closed" ( channel as Handle ) as Boolean
' declare function __ChannelReceiverIsClosed lib "basically_runtime" alias "basically_channel_receiver_is_closed" ( channel as Handle ) as Boolean

unsafe function __ChannelNew( held mutable, capacity as Int64 ) as Handle
	var size = 0
	var align = 0
	__ChannelLayout( held, size, align )
	return __ChannelAllocate( capacity, size, align )
endfunction

' A status of 0 is that the value was moved, and otherwise held is unchanged
unsafe function __ChannelSend( channel as Handle, held mutable, token as Handle, time as Int64 ) as Int64
	var box = __AddressHandle( 0 )
	var status = __ChannelSendBytes( channel, __ChannelOffer( held, box ), token, time )
	__ChannelOffered( held, box, status = 0 )
	return status
endfunction

unsafe function __ChannelSendFor( channel as Handle, held mutable, token as Handle, duration as Int64 ) as Int64
	var box = __AddressHandle( 0 )
	var status = __ChannelSendBytesFor( channel, __ChannelOffer( held, box ), token, duration )
	__ChannelOffered( held, box, status = 0 )
	return status
endfunction

unsafe function __ChannelReceive( channel as Handle, held mutable, token as Handle, time as Int64 ) as Int64
	var box = __AddressHandle( 0 )
	var status = __ChannelReceiveBytes( channel, __ChannelSlot( held, box ), token, time )
	__ChannelReceived( held, box, status = 0 )
	return status
endfunction

unsafe function __ChannelReceiveFor( channel as Handle, held mutable, token as Handle, duration as Int64 ) as Int64
	var box = __AddressHandle( 0 )
	var status = __ChannelReceiveBytesFor( channel, __ChannelSlot( held, box ), token, duration )
	__ChannelReceived( held, box, status = 0 )
	return status
endfunction

' Moves a value that no Receiver is left for into held, or gives false
unsafe function __ChannelDiscard( channel as Handle, held mutable ) as Boolean
	var box = __AddressHandle( 0 )
	var found = __ChannelDiscardBytes( channel, __ChannelSlot( held, box ) )
	__ChannelReceived( held, box, found )
	return found
endfunction


namespace std.channel
	' What send throws when no Receiver is left
	class ClosedError
		function message( ) as String
			return "The channel has no receivers"
		endfunction
	endclass

	' Puts values into a channel.  Copies are more Senders of the same channel,
	' which closes when the last of them does.  One that was not opened, or was
	' closed, cannot be used
	class Sender( of T ) unsafe sendable
		private var channel as Handle

		unsafe function Sender( )
			channel = __AddressHandle( 0 )
		endfunction

		unsafe function Sender( readonly other as std.channel.Sender( of T ) )
			channel = other.channel
			if not is_null( channel ) then
				__ChannelRetainSender( channel )
			endif
		endfunction

		unsafe function ~Sender( )
			if not is_null( channel ) then
				__ChannelReleaseSender( channel )
			endif
		endfunction

		unsafe function __IsOpen( ) as Boolean
			return not is_null( channel )
		endfunction

		unsafe function __Open( channel as Handle )
			self.channel = channel
		endfunction

		private unsafe function check_open( )
			if is_null( channel ) then
				precondition_violation( "the Sender is not open" )
			endif
		endfunction

		' The value stays in held unless this gives 0
		private unsafe function offer( held as __Maybe( of T ) mutable, token as Handle, time as Int64 ) as Int64
			check_open( )
			var status = __ChannelSend( channel, held, token, time )
			if status = 2 then
				throw std.task.CancelledError( )
			endif
			return status
		endfunction

		private unsafe function offer_for( held as __Maybe( of T ) mutable, token as Handle, duration as Int64 ) as Int64
			check_open( )
			var status = __ChannelSendFor( channel, held, token, duration )
			if status = 2 then
				throw std.task.CancelledError( )
			endif
			return status
		endfunction

		' Waits while the channel is full
		unsafe function send( value as T )
			var held = __Maybe( of T )( )
			held.value = value
			if offer( held, __AddressHandle( 0 ), 9223372036854775807 ) <> 0 then
				throw std.channel.ClosedError( )
			endif
		endfunction

		' The same, and throws a std.task.CancelledError when token is cancelled
		unsafe function send( value as T, readonly token as std.task.Token )
			var held = __Maybe( of T )( )
			held.value = value
			if offer( held, token.__State( ), 9223372036854775807 ) <> 0 then
				throw std.channel.ClosedError( )
			endif
		endfunction

		' Waits at most time for room.  Gives nothing when the value was sent, and
		' the value when it was not, as time ran out or no Receiver is left
		unsafe function try_send_for( of R, P )( value as T, time as std.time.BasicDuration( of R, P ) ) as Optional( of T )
			var held = __Maybe( of T )( )
			held.value = value
			if offer_for( held, __AddressHandle( 0 ), time.ceil( std.time.Duration ).count( ) ) <> 0 then
				return std.some( __TakeValue( held ) )
			endif
			return Optional( of T )( )
		endfunction

		unsafe function try_send_for( of R, P )( value as T, time as std.time.BasicDuration( of R, P ), readonly token as std.task.Token ) as Optional( of T )
			var held = __Maybe( of T )( )
			held.value = value
			if offer_for( held, token.__State( ), time.ceil( std.time.Duration ).count( ) ) <> 0 then
				return std.some( __TakeValue( held ) )
			endif
			return Optional( of T )( )
		endfunction

		' Whether no Receiver is left.  Once true it stays true
		unsafe function is_closed( ) as Boolean
			check_open( )
			return __ChannelSenderIsClosed( channel )
		endfunction

		unsafe function close( )
			check_open( )
			__ChannelReleaseSender( channel )
			channel = __AddressHandle( 0 )
		endfunction
	endclass

	' Takes values out of a channel.  Copies are more Receivers of the same
	' channel, and each value goes to one of them.  One that was not opened, or
	' was closed, cannot be used
	class Receiver( of T ) unsafe sendable
		private var channel as Handle

		unsafe function Receiver( )
			channel = __AddressHandle( 0 )
		endfunction

		unsafe function Receiver( readonly other as std.channel.Receiver( of T ) )
			channel = other.channel
			if not is_null( channel ) then
				__ChannelRetainReceiver( channel )
			endif
		endfunction

		unsafe function ~Receiver( )
			if not is_null( channel ) then
				release( )
			endif
		endfunction

		unsafe function __IsOpen( ) as Boolean
			return not is_null( channel )
		endfunction

		unsafe function __Open( channel as Handle )
			self.channel = channel
		endfunction

		private unsafe function check_open( )
			if is_null( channel ) then
				precondition_violation( "the Receiver is not open" )
			endif
		endfunction

		' The last Receiver destroys what no one is left to receive
		private unsafe function release( )
			if __ChannelReleaseReceiver( channel ) then
				var held = __Maybe( of T )( )
				while __ChannelDiscard( channel, held )
					held = __Maybe( of T )( )
				wend
				__ChannelFree( channel )
			endif
		endfunction

		private unsafe function take( token as Handle, time as Int64 ) as Optional( of T )
			check_open( )
			var held = __Maybe( of T )( )
			var status = __ChannelReceive( channel, held, token, time )
			if status = 2 then
				throw std.task.CancelledError( )
			endif
			if status = 0 then
				return std.some( __TakeValue( held ) )
			endif
			return Optional( of T )( )
		endfunction

		private unsafe function take_for( token as Handle, duration as Int64 ) as Optional( of T )
			check_open( )
			var held = __Maybe( of T )( )
			var status = __ChannelReceiveFor( channel, held, token, duration )
			if status = 2 then
				throw std.task.CancelledError( )
			endif
			if status = 0 then
				return std.some( __TakeValue( held ) )
			endif
			return Optional( of T )( )
		endfunction

		' Waits for a value.  Nothing when the channel is closed and empty
		unsafe function receive( ) as Optional( of T )
			return take( __AddressHandle( 0 ), 9223372036854775807 )
		endfunction

		' The same, and throws a std.task.CancelledError when token is cancelled
		unsafe function receive( readonly token as std.task.Token ) as Optional( of T )
			return take( token.__State( ), 9223372036854775807 )
		endfunction

		' Waits at most time.  Nothing when time ran out, or the channel is closed
		' and empty, which is_closed( ) tells apart
		unsafe function try_receive_for( of R, P )( time as std.time.BasicDuration( of R, P ) ) as Optional( of T )
			return take_for( __AddressHandle( 0 ), time.ceil( std.time.Duration ).count( ) )
		endfunction

		unsafe function try_receive_for( of R, P )( time as std.time.BasicDuration( of R, P ), readonly token as std.task.Token ) as Optional( of T )
			return take_for( token.__State( ), time.ceil( std.time.Duration ).count( ) )
		endfunction

		' Whether no Sender is left, and nothing is left to receive.  Once true it
		' stays true
		unsafe function is_closed( ) as Boolean
			check_open( )
			return __ChannelReceiverIsClosed( channel )
		endfunction

		unsafe function close( )
			check_open( )
			release( )
			channel = __AddressHandle( 0 )
		endfunction
	endclass

	' Makes a channel that holds up to capacity values, and gives its two ends,
	' which must not be open
	unsafe function open( of T )( sender as std.channel.Sender( of T ) mutable, receiver as std.channel.Receiver( of T ) mutable, capacity as Int64 ) where std.refl.sendable( T )
		if capacity < 1 then
			precondition_violation( "capacity must be positive" )
		endif
		if sender.__IsOpen( ) or receiver.__IsOpen( ) then
			precondition_violation( "an end is already open" )
		endif
		var held = __Maybe( of T )( )
		var channel = __ChannelNew( held, capacity )
		if is_null( channel ) then
			precondition_violation( "capacity is too large" )
		endif
		sender.__Open( channel )
		receiver.__Open( channel )
	endfunction
endnamespace

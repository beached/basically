' import std.probe: a test of the channel intrinsics

declare function __ChannelNew intrinsic "channel_new" ( held mutable, capacity as Int64 ) as Handle
declare function __ChannelSend intrinsic "channel_send" ( channel as Handle, held mutable, token as Handle, time as Int64 ) as Int64
declare function __ChannelReceive intrinsic "channel_receive" ( channel as Handle, held mutable, token as Handle, time as Int64 ) as Int64
declare function __ChannelDiscard intrinsic "channel_discard" ( channel as Handle, held mutable ) as Boolean
declare function __ReleaseSender lib "basically_runtime" alias "basically_channel_release_sender" ( channel as Handle )
declare function __ReleaseReceiver lib "basically_runtime" alias "basically_channel_release_receiver" ( channel as Handle ) as Boolean
declare function __ChannelFree lib "basically_runtime" alias "basically_channel_free" ( channel as Handle )

namespace std.probe
	' Sends value through a channel of one slot and back, several times round,
	' tries a send that cannot be done, and leaves one to be discarded
	unsafe function through( of T )( value as T, again as T, left as T ) as T
		var held = __Maybe( of T )( )
		var channel = __ChannelNew( held, 1 )
		var none = __AddressHandle( 0 )
		held.value = value
		for i = 0 to 3
			if __ChannelSend( channel, held, none, 0 ) <> 0 then
				std.io.println( "send failed" )
			endif
			if held.full then
				std.io.println( "still held after send" )
			endif
			if __ChannelReceive( channel, held, none, 0 ) <> 0 then
				std.io.println( "receive failed" )
			endif
		next
		var result = __TakeValue( held )
		var first = __Maybe( of T )( )
		first.value = again
		_ = __ChannelSend( channel, first, none, 0 )
		var second = __Maybe( of T )( )
		second.value = left
		if __ChannelSend( channel, second, none, 0 ) <> 3 or not second.full then
			std.io.println( "full channel took a value" )
		endif
		__ReleaseSender( channel )
		if __ReleaseReceiver( channel ) then
			var rest = __Maybe( of T )( )
			var count = 0
			while __ChannelDiscard( channel, rest )
				count = count + 1
				rest = __Maybe( of T )( )
			wend
			std.io.println( "discarded={}", count )
			__ChannelFree( channel )
		endif
		return result
	endfunction
endnamespace

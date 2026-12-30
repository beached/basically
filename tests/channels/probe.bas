' import std.probe: a test of std.channel's operations on the slots, which its
' intrinsics give the addresses in

import std.channel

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
		__ChannelReleaseSender( channel )
		if __ChannelReleaseReceiver( channel ) then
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

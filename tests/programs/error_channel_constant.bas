' EXPECT: error it uses a channel
import std.channel

function First( ) as Int64
	var sender as std.channel.Sender( of Int64 )
	var receiver as std.channel.Receiver( of Int64 )
	std.channel.open( sender, receiver, 1 )
	sender.send( 1 )
	var value = receiver.receive( )
	return value.take( )
endfunction

const x = First( )

function Main( ) as Int32
	return 0
endfunction

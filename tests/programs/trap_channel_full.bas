' EXPECT: trap
' MESSAGE: Main: waiting to send on channel #1
' Nothing receives from a full channel, in a program with no tasks
import std.channel

function Main( ) as Int32
	var sender as std.channel.Sender( of Int64 )
	var receiver as std.channel.Receiver( of Int64 )
	std.channel.open( sender, receiver, 1 )
	sender.send( 1 )
	sender.send( 2 )
	return 0
endfunction

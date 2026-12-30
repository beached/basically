' EXPECT: trap
' MESSAGE: waiting to receive on channel #1
' Main waits for a consumer while it still holds the Sender
import std.channel
import std.task

function Main( ) as Int32
	var sender as std.channel.Sender( of Int64 )
	var receiver as std.channel.Receiver( of Int64 )
	std.channel.open( sender, receiver, 1 )
	var consumer = std.task.run( function( )
		_ = receiver.receive( )
		_ = receiver.receive( )
	endfunction )
	sender.send( 1 )
	_ = std.task.wait( consumer )
	return 0
endfunction

' EXPECT: trap
' MESSAGE: waiting to receive on channel #2
' A detached task and Main wait for each other
import std.channel
import std.task

function Main( ) as Int32
	var sender as std.channel.Sender( of Int64 )
	var receiver as std.channel.Receiver( of Int64 )
	std.channel.open( sender, receiver, 1 )
	var replies as std.channel.Sender( of Int64 )
	var inbox as std.channel.Receiver( of Int64 )
	std.channel.open( replies, inbox, 1 )
	std.task.detach( std.task.run( function( )
		var value = receiver.receive( )
		replies.send( value.take( ) )
	endfunction ) )
	_ = inbox.receive( )
	sender.send( 1 )
	return 0
endfunction

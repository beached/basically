' EXPECT: trap
' MESSAGE: waiting to receive on channel #2
' Two tasks that each receive from the other before they send
import std.channel
import std.task

function Relay( readonly from_other as std.channel.Receiver( of Int64 ), readonly to_other as std.channel.Sender( of Int64 ) )
	var value = from_other.receive( )
	to_other.send( value.take( ) )
endfunction

function Main( ) as Int32
	var first_sender as std.channel.Sender( of Int64 )
	var first_receiver as std.channel.Receiver( of Int64 )
	std.channel.open( first_sender, first_receiver, 1 )
	var second_sender as std.channel.Sender( of Int64 )
	var second_receiver as std.channel.Receiver( of Int64 )
	std.channel.open( second_sender, second_receiver, 1 )
	var one = std.task.run( function( ) Relay( first_receiver, second_sender ) )
	var two = std.task.run( function( ) Relay( second_receiver, first_sender ) )
	_ = std.task.wait( one )
	_ = std.task.wait( two )
	return 0
endfunction

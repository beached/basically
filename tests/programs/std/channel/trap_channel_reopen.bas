' EXPECT: trap
' MESSAGE: an end is already open
import std.channel

function Main( ) as Int32
	var sender as std.channel.Sender( of Int64 )
	var receiver as std.channel.Receiver( of Int64 )
	std.channel.open( sender, receiver, 1 )
	std.channel.open( sender, receiver, 1 )
	return 0
endfunction

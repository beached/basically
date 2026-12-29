' EXPECT: error std.channel.open
import std.channel

function Main( ) as Int32
	var sender as std.channel.Sender( of View( of Int64[] ) )
	var receiver as std.channel.Receiver( of View( of Int64[] ) )
	std.channel.open( sender, receiver, 1 )
	return 0
endfunction

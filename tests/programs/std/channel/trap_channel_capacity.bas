' EXPECT: trap
' MESSAGE: capacity must be positive
import std.channel

function Main( args as String[] ) as Int32
	var sender as std.channel.Sender( of Int64 )
	var receiver as std.channel.Receiver( of Int64 )
	std.channel.open( sender, receiver, args.size( ) - 1 )
	return 0
endfunction

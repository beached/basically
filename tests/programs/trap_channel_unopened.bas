' EXPECT: trap
' MESSAGE: the Receiver is not open
import std.channel

function Main( ) as Int32
	var receiver as std.channel.Receiver( of Int64 )
	_ = receiver.receive( )
	return 0
endfunction

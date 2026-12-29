' EXPECT: error std.channel.open
import std.channel

class Copies
	private var h as Handle

	unsafe function Copies( )
	endfunction

	unsafe function Copies( readonly other as Copies )
	endfunction
endclass

function Main( ) as Int32
	var sender as std.channel.Sender( of Copies )
	var receiver as std.channel.Receiver( of Copies )
	std.channel.open( sender, receiver, 1 )
	return 0
endfunction

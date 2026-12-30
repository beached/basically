' EXPECT: error owned
' A value that can only be moved cannot be used after it is sent
import std.channel

class Owned
	private var h as Handle
	var id = 0

	function Owned( id as Int64 )
		self.id = id
	endfunction
endclass

function Main( ) as Int32
	var sender as std.channel.Sender( of Owned )
	var receiver as std.channel.Receiver( of Owned )
	std.channel.open( sender, receiver, 1 )
	var owned = Owned( 1 )
	sender.send( owned )
	std.io.println( owned.id )
	return 0
endfunction

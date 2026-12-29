' EXPECT: exit 0
' OUTPUT: 4611686018427387904
' A CONST that needs running code, before the destructor of a class that sends
' on a channel is declared
import std.channel

const Bit = 1 << 62

class Notifies
	private var out as std.channel.Sender( of Int64 )

	function Notifies( out as std.channel.Sender( of Int64 ) )
		self.out = out
	endfunction

	unsafe function ~Notifies( )
		try
			out.send( Bit )
		catch( _ )
			std.io.println( "not sent" )
		endtry
	endfunction
endclass

unsafe function Main( ) as Int32
	var sender as std.channel.Sender( of Int64 )
	var receiver as std.channel.Receiver( of Int64 )
	std.channel.open( sender, receiver, 1 )
	var notifies = Notifies( sender )
	_ = notifies
	std.io.println( "{}", Bit )
	return 0
endfunction

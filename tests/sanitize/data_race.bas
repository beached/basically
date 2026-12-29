' EXPECT: exit 66
' MESSAGE: ThreadSanitizer: data race
' Two tasks write the same memory, with nothing to order them.  They exchange
' values between writes, so that both are running, on two threads
import std.task
import std.channel

unsafe function Write( address as Int64, readonly ready as std.channel.Sender( of Int64 ), readonly other as std.channel.Receiver( of Int64 ) ) as Int64
	var value = { 1 } as Int64[]
	for n = 1 to 200
		ready.send( n )
		_ = other.receive( )
		copy_to_handle( value, std.sys.to_handle( address ) )
	next
	return 0
endfunction

unsafe function Main( ) as Int32
	var shared = { 0 } as Int64[]
	var address = std.sys.address( shared )
	var first_sender as std.channel.Sender( of Int64 )
	var first_receiver as std.channel.Receiver( of Int64 )
	std.channel.open( first_sender, first_receiver, 1 )
	var second_sender as std.channel.Sender( of Int64 )
	var second_receiver as std.channel.Receiver( of Int64 )
	std.channel.open( second_sender, second_receiver, 1 )
	var first = std.task.run( function( ) Write( address, first_sender, second_receiver ) )
	var second = std.task.run( function( ) Write( address, second_sender, first_receiver ) )
	_ = std.task.wait( first )
	_ = std.task.wait( second )
	std.io.println( shared[0] )
	return 0
endfunction

' EXPECT: exit 0
' OUTPUT: got 1
' OUTPUT: destroy 1
' OUTPUT: unsent 3
' OUTPUT: retried 3 true
' OUTPUT: destroy 3
' OUTPUT: closing
' OUTPUT: destroy 2
' OUTPUT: closed
' OUTPUT: destroy 4
' OUTPUT: refused
' OUTPUT: large=139 number 100
' OUTPUT: task=42
' Values that can only be moved go through a channel, and each is destroyed
' exactly once, also the ones that are never received
import std.channel
import std.task
import std.time

class Owned
	private var h as Handle
	var id = 0

	function Owned( id as Int64 )
		self.id = id
	endfunction

	function ~Owned( )
		if id <> 0 then
			std.io.println( "destroy {}", id )
		endif
	endfunction
endclass

class Large
	var data as Int64[const 40]
	var name = ""

	function Large( )
	endfunction
endclass

function MoveOnly( )
	var sender as std.channel.Sender( of Owned )
	var receiver as std.channel.Receiver( of Owned )
	std.channel.open( sender, receiver, 1 )
	sender.send( Owned( 1 ) )
	scope
		var first = receiver.receive( )
		var owned = first.take( )
		std.io.println( "got {}", owned.id )
	endscope
	sender.send( Owned( 2 ) )
	var unsent = sender.try_send_for( Owned( 3 ), std.time.milliseconds( 1 ) )
	scope
		var held = unsent.take( )
		std.io.println( "unsent {}", held.id )
		var again = sender.try_send_for( held, std.time.seconds( 0 ) )
		var back = again.take( )
		std.io.println( "retried {} {}", back.id, not sender.is_closed( ) )
	endscope
	std.io.println( "closing" )
	receiver.close( )
	std.io.println( "closed" )
	try
		sender.send( Owned( 4 ) )
	catch( _ as std.channel.ClosedError )
		std.io.println( "refused" )
	endtry
endfunction

function Big( )
	var sender as std.channel.Sender( of Large )
	var receiver as std.channel.Receiver( of Large )
	std.channel.open( sender, receiver, 2 )
	var value = Large( )
	for i = 0 to 40
		value.data[i] = 100 + i
	next
	value.name = std.format( "number {}", 100 )
	sender.send( value )
	var got = receiver.receive( )
	var large = got.take( )
	std.io.println( "large={} {}", large.data[39], large.name )
endfunction

' A task can be passed to another, which waits for it
function Tasks( )
	var sender as std.channel.Sender( of std.Task( of Int64 ) )
	var receiver as std.channel.Receiver( of std.Task( of Int64 ) )
	std.channel.open( sender, receiver, 1 )
	sender.send( std.task.run( function( ) 42 ) )
	var got = receiver.receive( )
	std.io.println( "task={}", std.task.wait( got.take( ) ) )
endfunction

function Main( ) as Int32
	MoveOnly( )
	Big( )
	Tasks( )
	return 0
endfunction

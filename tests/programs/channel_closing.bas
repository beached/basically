' EXPECT: exit 0
' OUTPUT: unwound bad
' OUTPUT: unwound bad
' OUTPUT: moved 1,2,3
' OUTPUT: destroy 1
' OUTPUT: refused
' OUTPUT: destroy 2
' OUTPUT: cancelled send
' OUTPUT: notified 3,4
' OUTPUT: nested
' OUTPUT: destroy 7
' OUTPUT: nested done
' How ends and values end: an error that leaves while a task waits, ends moved
' into tasks, values a send destroys, and destructors that use channels
import std.channel
import std.task
import std.time

class Bad
endclass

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

' Tells a channel when it is destroyed
class Notifies
	private var sender as std.channel.Sender( of Int64 )
	private var id = 0

	function Notifies( readonly sender as std.channel.Sender( of Int64 ), id as Int64 )
		self.sender = sender
		self.id = id
	endfunction

	function ~Notifies( )
		if id <> 0 then
			try
				sender.send( id )
			catch( _ )
				std.io.println( "not notified" )
			endtry
		endif
	endfunction
endclass

function Fail( )
	throw Bad( )
endfunction

' The task is destroyed before the Sender, which was declared before it
function Unwinding( )
	var sender as std.channel.Sender( of Int64 )
	var receiver as std.channel.Receiver( of Int64 )
	std.channel.open( sender, receiver, 1 )
	var consumer = std.task.run( function( )
		while true
			_ = receiver.receive( )
		wend
	endfunction )
	_ = consumer
	sender.send( 1 )
	Fail( )
endfunction

' The same for a task that waits for room
function UnwindingSender( )
	var sender as std.channel.Sender( of Int64 )
	var receiver as std.channel.Receiver( of Int64 )
	std.channel.open( sender, receiver, 1 )
	var producer = std.task.run( function( )
		while true
			sender.send( 1 )
		wend
	endfunction )
	_ = producer
	_ = receiver.receive( )
	Fail( )
endfunction

' The ends are only in the tasks, so the channel closes when the producer ends
function Produce( readonly sender as std.channel.Sender( of Int64 ) )
	for i = 1 to 4
		sender.send( i )
	next
endfunction

function Consume( readonly receiver as std.channel.Receiver( of Int64 ) ) as String
	var text = ""
	while true
		var value = receiver.receive( )
		if not value.has_value( ) then
			return text
		endif
		if text.size( ) > 0 then
			text = text + ","
		endif
		text = text + std.format( "{}", value.take( ) )
	wend
endfunction

function StartPipe( ) as std.Task( of String )
	var sender as std.channel.Sender( of Int64 )
	var receiver as std.channel.Receiver( of Int64 )
	std.channel.open( sender, receiver, 1 )
	var consumer = std.task.run( function( ) Consume( receiver ) )
	std.task.detach( std.task.run( function( ) Produce( sender ) ) )
	return consumer
endfunction

function Destroyed( )
	var sender as std.channel.Sender( of Owned )
	var receiver as std.channel.Receiver( of Owned )
	std.channel.open( sender, receiver, 1 )
	receiver.close( )
	try
		sender.send( Owned( 1 ) )
	catch( _ as std.channel.ClosedError )
		std.io.println( "refused" )
	endtry
	var stop = std.task.Token( )
	stop.cancel( )
	try
		sender.send( Owned( 2 ), stop )
	catch( _ as std.task.CancelledError )
		std.io.println( "cancelled send" )
	endtry
endfunction

' The last Receiver destroys what is left, whose destructors send
function Reenters( )
	var notices as std.channel.Sender( of Int64 )
	var inbox as std.channel.Receiver( of Int64 )
	std.channel.open( notices, inbox, 4 )
	var sender as std.channel.Sender( of Notifies )
	var receiver as std.channel.Receiver( of Notifies )
	std.channel.open( sender, receiver, 2 )
	sender.send( Notifies( notices, 3 ) )
	sender.send( Notifies( notices, 4 ) )
	receiver.close( )
	var first = inbox.receive( )
	var second = inbox.receive( )
	std.io.println( "notified {},{}", first.take( ), second.take( ) )
endfunction

' A value that is left in a channel has the last Receiver of another, which
' has a value too
function Nested( )
	var sender as std.channel.Sender( of std.channel.Receiver( of Owned ) )
	var receiver as std.channel.Receiver( of std.channel.Receiver( of Owned ) )
	std.channel.open( sender, receiver, 1 )
	scope
		var inner as std.channel.Sender( of Owned )
		var outlet as std.channel.Receiver( of Owned )
		std.channel.open( inner, outlet, 1 )
		inner.send( Owned( 7 ) )
		sender.send( outlet )
	endscope
	std.io.println( "nested" )
	receiver.close( )
	std.io.println( "nested done" )
endfunction

function Main( ) as Int32
	try
		Unwinding( )
	catch( _ as Bad )
		std.io.println( "unwound bad" )
	endtry
	try
		UnwindingSender( )
	catch( _ as Bad )
		std.io.println( "unwound bad" )
	endtry
	std.io.println( "moved {}", std.task.wait( StartPipe( ) ) )
	Destroyed( )
	Reenters( )
	Nested( )
	return 0
endfunction

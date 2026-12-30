' The words of tests/word_slots/slot_probe.bas: every thread sees one global
' word, and has a thread local word of its own
import std.channel
import std.slot_probe
import std.task

function Add( ) as Int64
	for n = 0 to 1000
		std.slot_probe.add( 1 )
	next
	return 0
endfunction

' Holds its own value while Main holds another, on another thread
function Hold( readonly ready as std.channel.Sender( of Int64 ), readonly go as std.channel.Receiver( of Int64 ) ) as Int64
	var before = std.slot_probe.mine( )
	std.slot_probe.set_mine( 9 )
	ready.send( before )
	_ = go.receive( )
	return std.slot_probe.mine( )
endfunction

function Double( value as Int64 ) as Int64
	return value * 2
endfunction

function Main( ) as Int32
	' Another constant is still worked out beside the words
	const answer = Double( 21 )
	std.io.dumpln( " ", "start", std.slot_probe.total( ), std.slot_probe.mine( ), answer )

	var ready_sender as std.channel.Sender( of Int64 )
	var ready_receiver as std.channel.Receiver( of Int64 )
	std.channel.open( ready_sender, ready_receiver, 1 )
	var go_sender as std.channel.Sender( of Int64 )
	var go_receiver as std.channel.Receiver( of Int64 )
	std.channel.open( go_sender, go_receiver, 1 )

	std.slot_probe.set_mine( 7 )
	' Nothing waits for the task until both have set their word, so it cannot
	' be running on this thread
	var holder = std.task.run( function( ) Hold( ready_sender, go_receiver ) )
	var before = ready_receiver.receive( )
	var here = std.slot_probe.mine( )
	go_sender.send( 0 )
	std.io.dumpln( " ", "thread", before.value_or( -1 ), here, std.task.wait( holder ) )

	var first = std.task.run( function( ) Add( ) )
	var second = std.task.run( function( ) Add( ) )
	var third = std.task.run( function( ) Add( ) )
	_ = std.task.wait( first )
	_ = std.task.wait( second )
	_ = std.task.wait( third )
	std.io.dumpln( " ", "shared", std.slot_probe.total( ), std.slot_probe.other( ) )
	return 0
endfunction

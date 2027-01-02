' EXPECT: exit 0
' NATIVE ONLY
' FLAGS: --allow-reserved
' OUTPUT: running true
' OUTPUT: timed out true
' OUTPUT: token true, still running true
' OUTPUT: task true
' OUTPUT: terminated 15
' OUTPUT: again 15
' OUTPUT: signal after end true
' OUTPUT: interrupted 2
' OUTPUT: destroyed true
' OUTPUT: killed true
' OUTPUT: detached true
' OUTPUT: moved 10
' OUTPUT: in a task 3
' Waiting for a process, ending one, and letting one go
import std.process
import std.signal
import std.task
import std.task_runtime
import std.time

function Sleeper( ) as std.process.Command
	return std.process.Command( "sleep", { "30" } )
endfunction

' Whether there is a process of the number, a zombie too
unsafe function Exists( pid as Int64 ) as Boolean
	return std.platform.posix.kill( pid as Int32, 0 as Int32 ) = 0 as Int32
endfunction

function Dropped( ) as Int64
	var child = std.process.start( Sleeper( ) )
	return child.id( )
endfunction

' One that does not end when asked to
function Stubborn( ) as Int64
	var child = std.process.start( std.process.Command( "sh", { "-c", "trap '' TERM; exec sleep 30" } ) )
	std.time.sleep( std.time.milliseconds( 200 ) )
	return child.id( )
endfunction

function Waits( ) as Boolean
	var child = std.process.start( Sleeper( ) )
	try
		_ = child.wait( )
	catch( _ as std.task.CancelledError )
		return true
	endtry
	return false
endfunction

unsafe function Main( ) as Int32
	var child = std.process.start( Sleeper( ) )
	std.io.println( "running {}", not child.poll( ).has_value( ) )
	std.io.println( "timed out {}", not child.wait_for( std.time.milliseconds( 30 ) ).has_value( ) )

	var limit = std.task.Token( ).child( std.time.milliseconds( 30 ) )
	try
		_ = child.wait( limit )
	catch( _ as std.task.CancelledError )
		std.io.println( "token true, still running {}", not child.poll( ).has_value( ) )
	endtry

	var waiting = std.task.run( Waits )
	std.time.sleep( std.time.milliseconds( 100 ) )
	std.task.cancel( waiting )
	std.io.println( "task {}", std.task.wait( waiting ) )

	child.terminate( )
	std.io.println( "terminated {}", child.wait( ).signal_number( ).value( ) )
	std.io.println( "again {}", child.poll( ).value( ).signal_number( ).value( ) )
	try
		child.kill( )
	catch( _ as std.process.ProcessError )
		std.io.println( "signal after end true" )
	endtry

	var other = std.process.start( Sleeper( ) )
	other.send( std.signal.Signal.interrupt )
	std.io.println( "interrupted {}", other.wait( ).signal_number( ).value( ) )

	std.io.println( "destroyed {}", not Exists( Dropped( ) ) )
	std.io.println( "killed {}", not Exists( Stubborn( ) ) )

	var released = std.process.start( std.process.Command( "sleep", { "0.2" } ) )
	var pid = released.id( )
	released.detach( )
	var gone = false
	for n = 0 to 500
		if not Exists( pid ) then
			gone = true
			break
		endif
		std.time.sleep( std.time.milliseconds( 10 ) )
	next
	std.io.println( "detached {}", gone )

	var children as std.process.Child[]
	for n = 0 to 5
		children.append( std.process.start( std.process.Command( "sh", { "-c", std.format( "exit {}", n ) } ) ) )
	next
	var total = 0
	while children.size( ) > 0
		var last = children.pop( )
		total = total + last.wait( ).code( ).value( ) as Int64
	wend
	std.io.println( "moved {}", total )

	var moved = std.process.start( std.process.Command( "sh", { "-c", "exit 3" } ) )
	var task = std.task.run( function( ) moved.wait( ).code( ).value( ) )
	std.io.println( "in a task {}", std.task.wait( task ) )
	return 0
endfunction

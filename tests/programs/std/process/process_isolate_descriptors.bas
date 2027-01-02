' EXPECT: exit 0
' NATIVE ONLY
' FLAGS: --allow-reserved
' OUTPUT: task got: through descriptor 7
' OUTPUT: descriptor 7 is not there
' OUTPUT: hello from the task
' OUTPUT: 11 descriptor numbers refused
' OUTPUT: done
import std.process
import std.task

declare function make_pipe lib "c" alias "pipe" ( ends as Int32[const 2] mutable ) as Int32
declare function close_descriptor lib "c" alias "close" ( fd as Int32 ) as Int32

function Listen( number as Int64 ) as String
	var reader = std.process.adopt_reader( number as Int32 )
	return reader.read_text( )
endfunction

unsafe function Read( number as Int64 ) as String
	try
		return Listen( number )
	catch( _ as std.process.ProcessError )
		return "descriptor " + number as String + " is not there"
	endtry
endfunction

function Speak( greeting as String ) as Boolean
	std.io.println( greeting )
	return true
endfunction

unsafe function Main( ) as Int32
	var ends as Int32[const 2]
	_ = make_pipe( ends )
	var options = std.process.Isolation( )
	options.pass_descriptor( ends[0], 7 )
	var writer = std.process.adopt_writer( ends[1] )
	writer.write( "through descriptor 7" )
	writer.close( )
	var task = std.process.isolate( options, Read, 7 )
	' The task has its own copies
	_ = close_descriptor( ends[0] )
	std.io.println( "task got: {}", std.task.wait( task ) )
	std.io.println( std.task.wait( std.process.isolate( Read, 7 ) ) )
	_ = std.task.wait( std.process.isolate( Speak, "hello from the task" ) )

	var refused = 0
	foreach number in { -1, 0, 1, 2, 3, 4, 1024, 5000, -7, 100000 }
		try
			options.pass_descriptor( 1 as Int32, number )
		catch( _ as std.process.ProcessError )
			refused += 1
		endtry
	next
	try
		options.pass_descriptor( 1 as Int32, 7 )
	catch( _ as std.process.ProcessError )
		refused += 1
	endtry
	std.io.println( "{} descriptor numbers refused", refused )
	std.io.println( "done" )
	return 0
endfunction

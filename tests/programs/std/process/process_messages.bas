' EXPECT: exit 0
' NATIVE ONLY
' OUTPUT: a.txt 3 {x, y}
' OUTPUT: 42
' OUTPUT: end
' OUTPUT: the message is not a Other
' OUTPUT: the message is over the limit
' OUTPUT: the pipe ended inside a message
' OUTPUT: what is in the pipe is not a message
' OUTPUT: cancelled, then 7
' OUTPUT: from the child: A.TXT 6
' Values sent through pipes with send and receive
import std.process
import std.task
import std.time

class Job
	var name = ""
	var count = 0
	var tags as String[]
endclass

class Other
	var name = ""
endclass

function Child( )
	var jobs = std.process.inherited_reader( 3 )
	var results = std.process.inherited_writer( 4 )
	loop
		var next_job = jobs.receive( Job )
		if not next_job.has_value( ) then
			break
		endif
		var job = next_job.value( )
		if job.name = "a.txt" then
			job.name = "A.TXT"
		endif
		job.count *= 2
		results.send( job )
	endloop
endfunction

function Show( readonly error as std.binary.DecodeError )
	std.io.println( "{}", error.text )
endfunction

function Main( args as String[] ) as Int32
	if args.size( ) > 1 then
		Child( )
		return 0
	endif

	var reader = std.process.PipeReader( )
	var writer = std.process.PipeWriter( )
	std.process.open_pipe( reader, writer )
	var job as Job
	job.name = "a.txt"
	job.count = 3
	job.tags = { "x", "y" }
	writer.send( job )
	writer.send( 42 )
	var first = reader.receive( Job ).value( )
	std.io.println( "{} {} {}", first.name, first.count, first.tags )
	std.io.println( "{}", reader.receive( Int64 ).value( ) )
	writer.close( )
	if not reader.receive( Job ).has_value( ) then
		std.io.println( "end" )
	endif

	std.process.open_pipe( reader, writer )
	writer.send( job )
	try
		_ = reader.receive( Other )
	catch( error as std.binary.DecodeError )
		Show( error )
	endtry

	std.process.open_pipe( reader, writer )
	reader.set_message_limit( 8 )
	writer.send( "more than eight bytes" )
	try
		_ = reader.receive( String )
	catch( error as std.binary.DecodeError )
		Show( error )
	endtry

	var raw = std.process.PipeReader( )
	var out = std.process.PipeWriter( )
	std.process.open_pipe( raw, out )
	out.write( "short" )
	out.close( )
	try
		_ = raw.receive( Int64 )
	catch( error as std.binary.DecodeError )
		Show( error )
	endtry

	std.process.open_pipe( raw, out )
	out.write( "this is text, not a message at all" )
	try
		_ = raw.receive( Int64 )
	catch( error as std.binary.DecodeError )
		Show( error )
	endtry

	std.process.open_pipe( raw, out )
	var source = std.task.Token( )
	source.cancel( )
	try
		_ = raw.receive( Int64, source )
	catch( _ as std.task.CancelledError )
		out.send( 7 )
		std.io.println( "cancelled, then {}", raw.receive( Int64 ).value( ) )
	endtry

	var command = std.process.Command( "/proc/self/exe", { "child" } )
	command.pipe_to_child( 3 )
	command.pipe_from_child( 4 )
	var child = std.process.start( command )
	var jobs = child.take_writer( 3 )
	var results = child.take_reader( 4 )
	jobs.send( job )
	jobs.close( )
	var result = results.receive( Job ).value( )
	std.io.println( "from the child: {} {}", result.name, result.count )
	_ = child.wait( )
	return 0
endfunction

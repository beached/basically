' EXPECT: exit 0
' NATIVE ONLY
' OUTPUT: shell got job
' OUTPUT: sparse a b c
' OUTPUT: only 0 1 2 5 9
' OUTPUT: child [task one] [task two] done
' OUTPUT: pipeline first second
' OUTPUT: wait closes 0
' OUTPUT: run rejects true
' OUTPUT: numbers true true true
' OUTPUT: not passed true true true
' Pipes to a child besides its standard streams
import std.process

' What this program does when it starts itself
function Child( ) as Int32
	var jobs = std.process.inherited_reader( 7 )
	var results = std.process.inherited_writer( 4 )
	var again = false
	try
		_ = std.process.inherited_reader( 7 )
	catch( _ as std.process.ProcessError )
		again = true
	endtry
	std.ensure( again, "taken twice" )
	var wrong_way = false
	try
		_ = std.process.inherited_writer( 5 )
	catch( _ as std.process.ProcessError )
		wrong_way = true
	endtry
	std.ensure( wrong_way, "the wrong end" )
	' What this one starts gets neither
	std.ensure( not std.process.run( "sh", { "-c", "test -e /proc/self/fd/7 || test -e /proc/self/fd/4" } ).success( ), "leaked" )
	while not jobs.at_end( )
		results.write_line( "[" + jobs.read_line( ) + "]" )
	wend
	return 0
endfunction

function Main( arguments as String[] ) as Int32
	if arguments.size( ) > 1 then
		return Child( )
	endif
	var command = std.process.Command( "sh", { "-c", "read line <&3; echo \"got $line\" >&4" } )
	command.pipe_to_child( 3 )
	command.pipe_from_child( 4 )
	var child = std.process.start( command )
	var jobs = child.take_writer( 3 )
	var results = child.take_reader( 4 )
	jobs.write_line( "job" )
	jobs.close( )
	std.io.println( "shell {}", results.read_line( ) )
	_ = child.wait( )

	' Numbers that cross the descriptors the pipes are made on
	command = std.process.Command( "bash", { "-c", "echo a >&9; echo b >&3; echo c >&40" } )
	command.pipe_from_child( 9 )
	command.pipe_from_child( 3 )
	command.pipe_from_child( 40 )
	child = std.process.start( command )
	var a = child.take_reader( 9 ).read_line( )
	var b = child.take_reader( 3 ).read_line( )
	var c = child.take_reader( 40 ).read_line( )
	std.io.println( "sparse {} {} {}", a, b, c )
	_ = child.wait( )

	command = std.process.Command( "sh", { "-c", "for n in 0 1 2 3 4 5 6 7 8 9 10; do [ -e /proc/$$/fd/$n ] && printf ' %s' $n; done" } )
	command.output = std.process.Stdio.pipe
	command.pipe_to_child( 9 )
	command.pipe_from_child( 5 )
	child = std.process.start( command )
	var output = child.take_output( )
	std.io.println( "only{}", output.read_text( ) )
	_ = child.wait( )

	command = std.process.Command( arguments[0], { "child" } )
	command.pipe_to_child( 7 )
	command.pipe_from_child( 4 )
	command.pipe_to_child( 5 )
	child = std.process.start( command )
	jobs = child.take_writer( 7 )
	results = child.take_reader( 4 )
	jobs.write( "task one\ntask two\n" )
	jobs.close( )
	var one = results.read_line( )
	var two = results.read_line( )
	var status = child.wait( )
	std.ensure( status.success( ), "the child" )
	std.io.println( "child {} {} done", one, two )

	var first = std.process.Command( "sh", { "-c", "echo first >&3" } )
	first.pipe_from_child( 3 )
	var second = std.process.Command( "sh", { "-c", "echo second >&3" } )
	second.pipe_from_child( 3 )
	var running = std.process.start( std.process.Pipeline( { first, second } ) )
	var from_first = running.take_reader( 0, 3 )
	var from_second = running.take_reader( 1, 3 )
	std.io.println( "pipeline {} {}", from_first.read_line( ), from_second.read_line( ) )
	_ = running.wait( )

	command = std.process.Command( "sh", { "-c", "cat <&3" } )
	command.pipe_to_child( 3 )
	child = std.process.start( command )
	std.io.println( "wait closes {}", child.wait( ).code( ).value( ) )

	try
		_ = std.process.run( command )
	catch( e as std.process.ProcessError )
		std.io.println( "run rejects {}", e.code = 0 as Int32 )
	endtry

	var refused as Boolean[]
	foreach number in { 2, 1024 }
		command = std.process.Command( "true" )
		command.pipe_to_child( number )
		try
			_ = std.process.start( command )
		catch( _ as std.process.ProcessError )
			refused.append( true )
		endtry
	next
	command = std.process.Command( "true" )
	command.pipe_to_child( 3 )
	command.pipe_from_child( 3 )
	try
		_ = std.process.start( command )
	catch( _ as std.process.ProcessError )
		refused.append( true )
	endtry
	std.io.println( "numbers {} {} {}", refused[0], refused[1], refused[2] )

	' Nothing there, a file, and a pipe of this program's own
	var file = std.io.open_write( "process_passed.tmp" )
	var reader = std.process.PipeReader( )
	var writer = std.process.PipeWriter( )
	std.process.open_pipe( reader, writer )
	refused = Boolean[0]
	foreach number in { 900, 3, 4 }
		try
			_ = std.process.inherited_reader( number )
		catch( _ as std.process.ProcessError )
			refused.append( true )
		endtry
	next
	std.io.println( "not passed {} {} {}", refused[0], refused[1], refused[2] )
	file.close( )
	std.io.delete_file( "process_passed.tmp" )
	return 0
endfunction

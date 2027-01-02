' EXPECT: exit 0
' NATIVE ONLY
' OUTPUT: 2 true
' OUTPUT: b
' OUTPUT: c
' OUTPUT: head true 13
' OUTPUT: y
' OUTPUT: failed false 1 3 bad
' OUTPUT: errors [one] [two]
' OUTPUT: single solo
' OUTPUT: input HELLO
' OUTPUT: large 3000000 true
' OUTPUT: started X Y 3
' OUTPUT: interior true
' OUTPUT: empty true
' OUTPUT: not found true true
' OUTPUT: limit true
' OUTPUT: cancelled true
' OUTPUT: destroyed true
' OUTPUT: waiting true true
' OUTPUT: signals 15 15 9 9
' OUTPUT: polled true errors oops
' OUTPUT: detached 0
' Pipelines of programs
import std.process
import std.task
import std.time

function Shell( readonly text as String ) as std.process.Command
	return std.process.Command( "sh", { "-c", text } )
endfunction

function Main( ) as Int32
	var result = std.process.run( std.process.Pipeline( { Shell( "printf 'c\na\nb\n'" ), std.process.Command( "sort" ), std.process.Command( "tail", { "-n", "2" } ) } ) )
	std.io.println( "{} {}", result.statuses.size( ) - 1, result.success( ) )
	std.io.print( result.output_text( ) )

	' The first is ended by SIGPIPE, which is not a failure there
	result = std.process.run( std.process.Pipeline( { std.process.Command( "yes" ), std.process.Command( "head", { "-n", "1" } ) } ) )
	std.io.println( "head {} {}", result.success( ), result.statuses[0].signal_number( ).value( ) )
	std.io.print( result.output_text( ) )

	try
		std.process.run( std.process.Pipeline( { std.process.Command( "true" ), Shell( "printf bad >&2; exit 3" ), std.process.Command( "cat" ) } ) ).check( )
	catch( e as std.process.ExitError )
		std.io.println( "failed false {} {} {}", e.stage, e.status.code( ).value( ), std.try_decode_utf8( e.errors ).value( ) )
	endtry

	result = std.process.run( std.process.Pipeline( { Shell( "printf one >&2" ), Shell( "printf two >&2" ) } ) )
	std.io.println( "errors [{}] [{}]", result.errors_text( 0 ), result.errors_text( 1 ) )

	result = std.process.run( std.process.Pipeline( { std.process.Command( "echo", { "solo" } ) } ) )
	std.io.print( "single {}", result.output_text( ) )

	var upper = std.process.Pipeline( { std.process.Command( "cat" ), std.process.Command( "tr", { "a-z", "A-Z" } ) } )
	std.io.println( "input {}", std.process.run( upper, "hello" ).checked( ).output_text( ) )

	var large = Byte[3000000]
	result = std.process.run( std.process.Pipeline( { std.process.Command( "cat" ), std.process.Command( "cat" ) } ), large )
	std.io.println( "large {} {}", result.output.size( ), result.success( ) )

	var commands = upper
	commands.commands[0].input = std.process.Stdio.pipe
	commands.commands[1].output = std.process.Stdio.pipe
	var running = std.process.start( commands )
	var input = running.take_input( )
	var output = running.take_output( )
	input.write( "x y" )
	input.close( )
	var text = output.read_text( )
	var ended = running.wait( )
	std.io.println( "started {} {}", text, ended.statuses.size( ) + 1 )

	var wrong = upper
	wrong.commands[0].output = std.process.Stdio.discard
	try
		_ = std.process.start( wrong )
	catch( e as std.process.ProcessError )
		std.io.println( "interior {}", e.code = 0 as Int32 )
	endtry
	try
		_ = std.process.run( std.process.Pipeline( ) )
	catch( e as std.process.ProcessError )
		std.io.println( "empty {}", e.code = 0 as Int32 )
	endtry

	' Those already started are ended
	var watch = std.time.now( )
	try
		_ = std.process.run( std.process.Pipeline( { std.process.Command( "sleep", { "30" } ), std.process.Command( "no_such_program_here" ) } ) )
	catch( e as std.process.ProcessError )
		std.io.println( "not found {} {}", e.code = 2 as Int32, std.time.now( ) - watch < std.time.seconds( 10 ) )
	endtry

	var limited = std.process.Pipeline( { std.process.Command( "yes" ), std.process.Command( "cat" ) } )
	limited.capture_limit = 100000
	try
		_ = std.process.run( limited )
	catch( e as std.process.ProcessError )
		std.io.println( "limit {}", e.code = 0 as Int32 )
	endtry

	var sleeping = std.process.Pipeline( { std.process.Command( "sleep", { "30" } ), std.process.Command( "sleep", { "30" } ) } )
	var source = std.task.Token( )
	watch = std.time.now( )
	try
		_ = std.process.run( sleeping, source.child( std.time.milliseconds( 200 ) ) )
	catch( _ as std.task.CancelledError )
		std.io.println( "cancelled {}", std.time.now( ) - watch < std.time.seconds( 10 ) )
	endtry

	watch = std.time.now( )
	if true then
		var left = std.process.start( sleeping )
		_ = left
	endif
	std.io.println( "destroyed {}", std.time.now( ) - watch < std.time.seconds( 2 ) )

	var waiting = std.process.start( sleeping )
	var none = not waiting.poll( ).has_value( )
	std.io.println( "waiting {} {}", none, not waiting.wait_for( std.time.milliseconds( 50 ) ).has_value( ) and not waiting.wait_for( std.time.milliseconds( 50 ), source ).has_value( ) )
	waiting.terminate( )
	var asked = waiting.wait( )
	waiting = std.process.start( sleeping )
	waiting.kill( )
	var killed = waiting.wait( source )
	std.io.println( "signals {} {} {} {}", asked.statuses[0].signal_number( ).value( ), asked.statuses[1].signal_number( ).value( ), killed.statuses[0].signal_number( ).value( ), killed.statuses[1].signal_number( ).value( ) )

	var noisy = std.process.Pipeline( { Shell( "printf oops >&2" ), std.process.Command( "cat" ) } )
	noisy.commands[0].errors = std.process.Stdio.pipe
	var finishing = std.process.start( noisy )
	var errors = finishing.take_errors( 0 )
	var said = errors.read_text( )
	_ = finishing.wait( )
	std.io.println( "polled {} errors {}", finishing.poll( ).has_value( ), said )

	var left = std.process.start( std.process.Pipeline( { std.process.Command( "true" ), std.process.Command( "true" ) } ) )
	left.detach( )
	std.io.println( "detached {}", left.size( ) )
	return 0
endfunction

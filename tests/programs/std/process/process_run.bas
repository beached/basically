' EXPECT: exit 0
' NATIVE ONLY
' OUTPUT: false 3 out err
' OUTPUT: hello
' OUTPUT: bytes 3 empty 0
' OUTPUT: large 4000000 4000000 true
' OUTPUT: early 100000 true
' OUTPUT: exit error 2 oops
' OUTPUT: checked fine
' OUTPUT: merged one two
' OUTPUT: redirected 0
' OUTPUT: limit true
' OUTPUT: two inputs true
' OUTPUT: timed out true
' OUTPUT: token true
' OUTPUT: grandchild true
' Running a program to its end, with its input, output and errors
import std.process
import std.task
import std.time

function Main( ) as Int32
	var result = std.process.run( "sh", { "-c", "printf out; printf err >&2; exit 3" } )
	std.io.println( "{} {} {} {}", result.success( ), result.status.code( ).value( ), result.output_text( ), result.errors_text( ) )

	std.io.println( std.process.run( std.process.Command( "cat" ), "hello" ).output_text( ) )

	var input = Byte[3]
	result = std.process.run( std.process.Command( "cat" ), input )
	std.io.println( "bytes {} empty {}", result.output.size( ), std.process.run( std.process.Command( "cat" ) ).output.size( ) )

	' Much more than a pipe holds, in all three directions at once
	var large = Byte[4000000]
	large[3999999] = 7u8 as Byte
	result = std.process.run( std.process.Command( "sh", { "-c", "tee /dev/stderr" } ), large )
	std.io.println( "large {} {} {}", result.output.size( ), result.errors.size( ), result.output[3999999] as UInt8 = 7u8 )

	' It stops reading before all of it is written
	result = std.process.run( std.process.Command( "head", { "-c", "100000" } ), large )
	std.io.println( "early {} {}", result.output.size( ), result.success( ) )

	try
		std.process.run( "sh", { "-c", "printf oops >&2; exit 2" } ).check( )
	catch( e as std.process.ExitError )
		std.io.println( "exit error {} {}", e.status.code( ).value( ), std.try_decode_utf8( e.errors ).value( ) )
	endtry
	std.io.println( "checked {}", std.process.run( "printf", { "fine" } ).checked( ).output_text( ) )

	var command = std.process.Command( "sh", { "-c", "printf 'one '; printf two >&2" } )
	command.errors = std.process.Stdio.merge
	std.io.println( "merged {}", std.process.run( command ).output_text( ) )

	command = std.process.Command( "echo", { "away" } )
	command.output = std.process.Stdio.discard
	std.io.println( "redirected {}", std.process.run( command ).output.size( ) )

	command = std.process.Command( "yes" )
	command.capture_limit = 100000
	try
		_ = std.process.run( command )
	catch( e as std.process.ProcessError )
		std.io.println( "limit {}", e.code = 0 as Int32 )
	endtry

	command = std.process.Command( "cat" )
	command.input = std.process.Stdio.inherit
	try
		_ = std.process.run( command, "text" )
	catch( e as std.process.ProcessError )
		std.io.println( "two inputs {}", e.code = 0 as Int32 )
	endtry

	var watch = std.time.now( )
	var slow = std.task.run( function( ) std.process.run( "sleep", { "30" } ).success( ) )
	try
		_ = std.task.wait( std.task.timeout( slow, std.time.milliseconds( 200 ) ) )
	catch( _ as std.task.TimeoutError )
		std.io.println( "timed out {}", std.time.now( ) - watch < std.time.seconds( 10 ) )
	endtry

	var source = std.task.Token( )
	try
		_ = std.process.run( std.process.Command( "sleep", { "30" } ), source.child( std.time.milliseconds( 200 ) ) )
	catch( _ as std.task.CancelledError )
		std.io.println( "token {}", std.time.now( ) - watch < std.time.seconds( 10 ) )
	endtry

	' What it started holds the pipe after it has ended
	try
		_ = std.process.run( std.process.Command( "sh", { "-c", "sleep 3 &" } ), source.child( std.time.milliseconds( 200 ) ) )
	catch( _ as std.task.CancelledError )
		std.io.println( "grandchild {}", std.time.now( ) - watch < std.time.seconds( 10 ) )
	endtry
	return 0
endfunction

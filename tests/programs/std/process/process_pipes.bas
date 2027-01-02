' EXPECT: exit 0
' NATIVE ONLY
' OUTPUT: [TODO: pipes] 0
' OUTPUT: line one|two||last true
' OUTPUT: counts 4 abcd 2 ef 0
' OUTPUT: some 3 abc 2 de 0
' OUTPUT: exact abc true de
' OUTPUT: kept true abc
' OUTPUT: deadline true def
' OUTPUT: broken true
' OUTPUT: writer blocked true
' OUTPUT: moved 100000
' OUTPUT: errors oops
' OUTPUT: waits 0
' OUTPUT: destroyed true
' Pipes within the program and to a child
import std.process
import std.task
import std.time

function Text( readonly bytes as Byte[] ) as String
	return std.try_decode_utf8( bytes ).value( )
endfunction

function Main( ) as Int32
	var command = std.process.Command( "grep", { "TODO" } )
	command.input = std.process.Stdio.pipe
	command.output = std.process.Stdio.pipe
	var child = std.process.start( command )
	var input = child.take_input( )
	var writer = std.task.run( function( )
		input.write_line( "TODO: pipes" )
		input.write_line( "done: plan" )
		input.close( )
	endfunction )
	var output = child.take_output( )
	while not output.at_end( )
		std.io.print( "[{}] ", output.read_line( ) )
	wend
	_ = std.task.wait( writer )
	std.io.println( child.wait( ).code( ).value( ) )

	var reader = std.process.PipeReader( )
	var into = std.process.PipeWriter( )
	std.process.open_pipe( reader, into )
	into.write( "one\r\ntwo\n\nlast" )
	into.close( )
	into.close( )
	var one = reader.read_line( )
	var two = reader.read_line( )
	var none = reader.read_line( )
	var last = reader.read_line( )
	std.io.println( "line {}|{}|{}|{} {}", one, two, none, last, reader.at_end( ) )

	std.process.open_pipe( reader, into )
	into.write( "abcdef" )
	into.close( )
	var first = reader.read_bytes( 4 )
	var rest = reader.read_bytes( 4 )
	std.io.println( "counts {} {} {} {} {}", first.size( ), Text( first ), rest.size( ), Text( rest ), reader.read_bytes( ).size( ) )

	' read_some gives what is there, while the writer is still open
	std.process.open_pipe( reader, into )
	into.write( "abc" )
	first = reader.read_some( 100 )
	into.write( "de" )
	into.close( )
	rest = reader.read_some( 100 )
	std.io.println( "some {} {} {} {} {}", first.size( ), Text( first ), rest.size( ), Text( rest ), reader.read_some( 100 ).size( ) )

	std.process.open_pipe( reader, into )
	into.write( "abcde" )
	into.close( )
	first = reader.read_exact( 3 )
	var early = false
	try
		_ = reader.read_exact( 3 )
	catch( _ as std.process.ProcessError )
		early = true
	endtry
	std.io.println( "exact {} {} {}", Text( first ), early, reader.read_text( ) )

	' What arrived before a cancelled read is not lost
	std.process.open_pipe( reader, into )
	into.write( "abc" )
	var source = std.task.Token( )
	var cancelled = false
	try
		_ = reader.read_exact( 6, source.child( std.time.milliseconds( 100 ) ) )
	catch( _ as std.task.CancelledError )
		cancelled = true
	endtry
	std.io.println( "kept {} {}", cancelled, Text( reader.read_some( 100 ) ) )

	into.write( "def" )
	cancelled = false
	try
		_ = reader.read_line( source.child( std.time.milliseconds( 100 ) ) )
	catch( _ as std.task.CancelledError )
		cancelled = true
	endtry
	std.io.println( "deadline {} {}", cancelled, Text( reader.read_some( 100 ) ) )

	reader.close( )
	try
		into.write( "nobody" )
	catch( e as std.process.ProcessError )
		std.io.println( "broken {}", e.code = 32 as Int32 )
	endtry

	std.process.open_pipe( reader, into )
	var big = Byte[1000000]
	try
		into.write_bytes( big, source.child( std.time.milliseconds( 100 ) ) )
	catch( _ as std.task.CancelledError )
		std.io.println( "writer blocked {}", true )
	endtry

	std.process.open_pipe( reader, into )
	var filler = std.task.run( function( )
		into.write_bytes( Byte[100000] )
		into.close( )
	endfunction )
	std.io.println( "moved {}", reader.read_bytes( ).size( ) )
	_ = std.task.wait( filler )

	command = std.process.Command( "sh", { "-c", "printf oops >&2" } )
	command.errors = std.process.Stdio.pipe
	child = std.process.start( command )
	var errors = child.take_errors( )
	std.io.println( "errors {}", errors.read_text( ) )
	_ = child.wait( )

	' wait closes an input that was not taken
	command = std.process.Command( "cat" )
	command.input = std.process.Stdio.pipe
	command.output = std.process.Stdio.discard
	child = std.process.start( command )
	std.io.println( "waits {}", child.wait( ).code( ).value( ) )

	var watch = std.time.now( )
	if true then
		var left = std.process.start( command )
		_ = left
	endif
	std.io.println( "destroyed {}", std.time.now( ) - watch < std.time.seconds( 1 ) )
	return 0
endfunction

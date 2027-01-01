' EXPECT: exit 0
' NATIVE ONLY
' OUTPUT: true 0
' OUTPUT: false 3
' OUTPUT: signal 9 false
' OUTPUT: not found true
' OUTPUT: [a b][*][$HOME][]
' OUTPUT: /usr
' OUTPUT: one x unset
' OUTPUT: cleared [] [two]
' OUTPUT: empty 0
' OUTPUT: merged out err
' OUTPUT: appended out out
' OUTPUT: input from a file
' OUTPUT: discarded true
' OUTPUT: path 0
' OUTPUT: relative 0
' OUTPUT: descriptors closed true
' OUTPUT: two ways true
' Starting programs: arguments, directory, environment and redirections
import std.process

function Run( readonly command as std.process.Command ) as std.process.ExitStatus
	var child = std.process.start( command )
	return child.wait( )
endfunction

' A shell command, whose output goes to the file
function Shell( readonly text as String ) as std.process.Command
	var command = std.process.Command( "/bin/sh", { "-c", text } )
	command.output_to_file( "process_start.tmp" )
	return command
endfunction

function Output( readonly command as std.process.Command ) as String
	std.ensure( Run( command ).success( ), "the command" )
	return std.io.read_text( "process_start.tmp" )
endfunction

function Main( ) as Int32
	var status = Run( std.process.Command( "true" ) )
	std.io.println( "{} {}", status.success( ), status.code( ).value( ) )
	status = Run( std.process.Command( "sh", { "-c", "exit 3" } ) )
	std.io.println( "{} {}", status.success( ), status.code( ).value( ) )
	status = Run( std.process.Command( "sh", { "-c", "kill -9 $$" } ) )
	std.io.println( "signal {} {}", status.signal_number( ).value( ), status.code( ).has_value( ) )
	try
		_ = std.process.start( std.process.Command( "no_such_program_here" ) )
	catch( e as std.process.ProcessError )
		std.io.println( "not found {}", e.code = 2 as Int32 )
	endtry

	' Nothing is a pattern or a variable to a shell that is not there
	var command = std.process.Command( "printf", { "[%s]", "a b", "*", "$HOME", "" } )
	command.output_to_file( "process_start.tmp" )
	std.io.println( Output( command ) )

	command = Shell( "pwd" )
	command.directory = "/usr"
	std.io.print( Output( command ) )

	command = Shell( "echo \"$ONE ${HOME:+x} ${TWO-unset}\"" )
	command.set_environment( "ONE", "first" )
	command.set_environment( "ONE", "one" )
	command.set_environment( "TWO", "two" )
	command.remove_environment( "TWO" )
	std.io.print( Output( command ) )

	command = Shell( "echo \"cleared [$HOME] [$TWO]\"" )
	command.clear_environment( )
	command.set_environment( "TWO", "two" )
	std.io.print( Output( command ) )

	command = std.process.Command( "/usr/bin/env" )
	command.clear_environment( )
	command.output_to_file( "process_start.tmp" )
	std.io.println( "empty {}", Output( command ).size( ) )

	command = Shell( "printf 'merged out '; printf 'err\n' >&2" )
	command.errors = std.process.Stdio.merge
	std.io.print( Output( command ) )

	command = std.process.Command( "echo", { "out" } )
	command.output_to_file( "process_start.tmp" )
	std.ensure( Run( command ).success( ), "the first" )
	command.append_output_to_file( "process_start.tmp" )
	std.ensure( Run( command ).success( ), "the second" )
	var lines = std.io.open_read( "process_start.tmp" )
	var first = lines.read_line( )
	std.io.println( "appended {} {}", first, lines.read_line( ) )

	std.io.write_text( "process_start_in.tmp", "input from a file" )
	command = std.process.Command( "cat" )
	command.input_from_file( "process_start_in.tmp" )
	command.output_to_file( "process_start.tmp" )
	std.io.println( Output( command ) )

	command = Shell( "read line || echo true" )
	command.input = std.process.Stdio.discard
	std.io.print( "discarded " + Output( command ) )

	' The program is looked for in the child's PATH
	command = std.process.Command( "sh", { "-c", "exit 0" } )
	command.set_environment( "PATH", "/no/such/place:/bin" )
	std.io.println( "path {}", Run( command ).code( ).value( ) )
	command = std.process.Command( "bin/sh", { "-c", "exit 0" } )
	command.directory = "/"
	std.io.println( "relative {}", Run( command ).code( ).value( ) )

	' A file that is open here is not open there
	var held = std.io.open_write( "process_start_held.tmp" )
	command = Shell( "ls /proc/self/fd | tr '\n' ' '" )
	var listed = Output( command )
	' 3 is what ls has open itself
	std.io.println( "descriptors closed {}", listed = "0 1 2 3 " )
	held.close( )

	command = std.process.Command( "true" )
	command.output = std.process.Stdio.discard
	command.output_to_file( "process_start.tmp" )
	try
		_ = std.process.start( command )
	catch( e as std.process.ProcessError )
		std.io.println( "two ways {}", e.code = 0 as Int32 )
	endtry

	std.io.delete_file( "process_start.tmp" )
	std.io.delete_file( "process_start_in.tmp" )
	std.io.delete_file( "process_start_held.tmp" )
	return 0
endfunction

' EXPECT: exit 0
' OUTPUT: Cannot open this file does not exist.txt: No such file or directory (2)
' OUTPUT: still running
' A file that cannot be opened throws an ErrorType with C's reason and errno
function Main( args as String[] ) as Int32
	try
		var text = std.io.read_text( "this file does not exist.txt" )
		std.io.println( "never" )
	catch( e as ErrorType )
		std.io.println( e.message( ) + " (" + e.code as String + ")" )
	endtry
	std.io.println( "still running" )
	return 0
endfunction

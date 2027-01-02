' EXPECT: exit 0
' OUTPUT: Cannot open this file does not exist.txt: No such file or directory (2)
' OUTPUT: true
' OUTPUT: still running
' A file that cannot be opened throws a FileSystemError with C's reason and errno
function Main( ) as Int32
	try
		var text = std.io.read_text( "this file does not exist.txt" )
		_ = text
		std.io.println( "never" )
	catch( e as std.fs.FileSystemError )
		std.io.println( "{} ({})", e.message( ), e.native_code )
		std.io.println( e.kind = std.fs.FileSystemErrorKind.not_found )
	endtry
	std.io.println( "still running" )
	return 0
endfunction

' EXPECT: exit 0
' OUTPUT: line 1: first
' OUTPUT: line 2: 
' OUTPUT: line 3: third
' OUTPUT: line 4: last
' Writing and reading files.  The file's name has the process id in it, as the
' test can run more than once at the same time
' The file functions are in std.io
alias io = std.io

declare function getpid lib "c" ( ) as Int32

unsafe function TestPath( ) as String
	return "basically_file_io_" + getpid( ) as String + ".txt"
endfunction

' Lines, with "\r\n" and a last line without a new line
function Lines( path as String )
	io.WriteText( path, "first\r\n\nthird\nlast" )
	var f = io.OpenRead( path )
	var n = 0
	while not f.AtEnd( )
		n = n + 1
		io.PrintLn( "line " + n as String + ": " + f.ReadLine( ) )
	wend
endfunction

' A File can be moved, such as into a function, but not copied
function Count( f as io.File mutable ) as Int64
	var count = 0
	while not f.AtEnd( )
		f.ReadLine( )
		count = count + 1
	wend
	return count
endfunction

unsafe function Main( args as String[] ) as Int32
	var path = TestPath( )
	Lines( path )

	' Appending, and the whole file as text
	io.AppendText( path, "\nmore" )
	if io.ReadText( path ) <> "first\r\n\nthird\nlast\nmore" then
		return 1
	endif

	' Bytes go through exactly, even ones that are not UTF-8, or 0
	var bytes = { 104 as UInt8 as Byte, 255 as UInt8 as Byte, 0 as UInt8 as Byte, 105 as UInt8 as Byte }
	io.WriteBytes( path, bytes )
	var back = io.ReadBytes( path )
	if back.Size( ) <> 4 or back[1] as UInt8 <> 255 or back[2] as UInt8 <> 0 or back[3] as UInt8 <> 105 then
		return 2
	endif
	' As text, the byte that is not UTF-8 becomes U+FFFD
	if io.ReadText( path ) <> "h\uFFFD\0i" then
		return 3
	endif

	' Reading part at a time
	var f = io.OpenRead( path )
	var two = f.ReadBytes( 2 )
	var rest = f.ReadBytes( 10 )
	if two.Size( ) <> 2 or rest.Size( ) <> 2 or not f.AtEnd( ) or f.ReadBytes( 1 ).Size( ) <> 0 then
		return 4
	endif
	f.Close( )
	if f.IsOpen( ) then
		return 5
	endif

	' More than one buffer's worth, a line at a time
	var out = io.OpenWrite( path )
	for n = 0 to 20000
		out.WriteLine( "line number " + n as String )
	next
	out.Close( )
	var big = io.OpenRead( path )
	var moved = Take( big )
	if big.IsOpen( ) or Count( moved ) <> 20000 then
		return 6
	endif

	io.DeleteFile( path )
	if io.FileExists( path ) then
		return 7
	endif
	return 0
endfunction

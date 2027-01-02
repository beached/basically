' EXPECT: exit 0
' OUTPUT: descriptor 0: zero
' OUTPUT: not passed on: true
' OUTPUT: past the limit: true 27
' OUTPUT: kept and written once: 100
' OUTPUT: Cannot close /dev/full: No space left on device, closed: true
' OUTPUT: read then write: one TWO
' OUTPUT: append and read: start, 10
' OUTPUT: cannot open with wx: 17
' OUTPUT: cannot open with q: 22
' OUTPUT: pipe: one two three
' What std.io.File does with the system's descriptors, on Linux.  The files'
' names have the process id in them, as the test can run more than once at the
' same time
alias io = std.io

declare function getpid lib "c" ( ) as Int32
declare function close lib "c" ( fd as Int32 ) as Int32
declare function fcntl lib "c" ( fd as Int32, command as Int32, argument as Int32 ) as Int32
declare function readlink lib "c" ( path as std.CString, units as Char8[] mutable, size as UInt64 ) as Int64
declare function signal lib "c" ( number as Int32, handler as Handle ) as Handle
declare function mkfifo lib "c" ( path as std.CString, mode as UInt32 ) as Int32

class Limit layout c
	var current = 0 as UInt64
	var most = 0 as UInt64
endclass

declare function getrlimit lib "c" ( resource as Int32, limit as Limit mutable ) as Int32
declare function setrlimit lib "c" ( resource as Int32, limit as Limit ) as Int32

unsafe function TestPath( name as String ) as String
	return "basically_file_descriptor_" + getpid( ) as String + "_" + name
endfunction

' Descriptor 0 is a file like any other once standard input is closed
unsafe function Zero( path as String )
	io.write_text( path, "zero" )
	_ = close( 0 )
	var f = io.open_read( path )
	io.println( "descriptor 0: {}", f.read_text( ) )
	f.close( )
endfunction

function EndsWith( readonly units as Char8[], readonly end as Char8[] ) as Boolean
	var at = units.size( ) - end.size( )
	if at < 0 then
		return false
	endif
	for n = 0 to end.size( )
		if units[at + n] <> end[n] then
			return false
		endif
	next
	return true
endfunction

' Whether the descriptor of path closes when another program is run
unsafe function ClosedOnExec( path as String ) as Boolean
	var f = io.open_read( path )
	_ = f
	for fd = 0 to 64
		var units as Char8[]
		units.resize( 4096 )
		var size = readlink( "/proc/self/fd/" + fd as String, units, 4096 )
		if size > 0 then
			units.resize( size )
			if EndsWith( units, path.code_units( ) ) then
				' F_GETFD and FD_CLOEXEC
				return fcntl( fd as Int32, 1 as Int32, 0 as Int32 ) = 1 as Int32
			endif
		endif
	next
	return false
endfunction

' A write that the system takes only part of keeps the rest, and does not write
' the first part again
unsafe function Partial( path as String )
	' SIGXFSZ ignored, so writing past the limit fails instead
	_ = signal( 25 as Int32, std.sys.to_handle( 1 ) )
	var was as Limit
	' RLIMIT_FSIZE
	_ = getrlimit( 1 as Int32, was )
	var small = was
	small.current = 10 as UInt64
	var f = io.open_write( path )
	var text = ""
	for n = 0 to 10
		text.append( "0123456789" )
	next
	f.write( text )
	_ = setrlimit( 1 as Int32, small )
	var failed = false
	var code = 0 as UInt64
	try
		f.flush( )
	catch( e as std.fs.FileSystemError )
		failed = e.operation = std.fs.FileSystemOperation.write
		code = e.native_code
	endtry
	' Nothing is printed until the limit is back, as standard output can be a
	' file.  EFBIG is File too large
	_ = setrlimit( 1 as Int32, was )
	io.println( "past the limit: {} {}", failed, code )
	f.close( )
	if io.read_text( path ) = text then
		io.println( "kept and written once: {}", text.size( ) )
	endif
endfunction

function Full( )
	var f = io.open_write( "/dev/full" )
	f.write( "text" )
	try
		f.close( )
	catch( e as std.fs.FileSystemError )
		io.println( "{}, closed: {}", e.message( ), not Open( f ) )
	endtry
endfunction

unsafe function Open( f as io.File mutable ) as Boolean
	return f.is_open( )
endfunction

' Writing after reading starts after what was read, not after what was read
' ahead
unsafe function ReadThenWrite( path as String )
	io.write_text( path, "one\ntwo\n" )
	scope
		var f = io.File( path, "r+" )
		_ = f.read_line( )
		f.write( "TWO" )
	endscope
	var check = io.open_read( path )
	var one = check.read_line( )
	var two = check.read_line( )
	io.println( "read then write: {} {}", one, two )

	io.write_text( path, "start, " )
	var f = io.File( path, "a+" )
	var start = f.read_text( )
	f.write( "end" )
	f.flush( )
	io.println( "append and read: {}{}", start, io.read_text( path ).code_units( ).size( ) )
endfunction

unsafe function Fails( path as String, mode as String )
	try
		var f = io.File( path, mode )
		_ = f
	catch( e as std.fs.FileSystemError )
		io.println( "cannot open with {}: {}", mode, e.native_code )
	endtry
endfunction

' A line of a pipe is given as it arrives, and writing keeps what has been read
unsafe function Pipe( path as String )
	_ = mkfifo( path, 384 as UInt32 )
	var f = io.File( path, "r+" )
	f.write( "one\ntwo\n" )
	var one = f.read_line( )
	f.write( "three\n" )
	var two = f.read_line( )
	var three = f.read_line( )
	io.println( "pipe: {} {} {}", one, two, three )
endfunction

unsafe function Main( ) as Int32
	var path = TestPath( "file" )
	Zero( path )
	io.println( "not passed on: {}", ClosedOnExec( path ) )
	Partial( path )
	Full( )
	ReadThenWrite( path )
	Fails( path, "wx" )
	Fails( path, "q" )
	var pipe = TestPath( "pipe" )
	Pipe( pipe )
	io.delete_file( pipe )
	io.delete_file( path )
	return 0
endfunction

' EXPECT: exit 0
' OUTPUT: done
' std.fs.open, and the functions of std.io.File that work with positions.  A
' line is printed for what is wrong.  The files' names have the process id in
' them, as the test can run more than once at the same time
import std.fs

alias io = std.io

declare function getpid lib "c" ( ) as Int32
declare function mkfifo lib "c" ( path as std.CString, mode as UInt32 ) as Int32
declare function symlink lib "c" ( target as std.CString, link as std.CString ) as Int32

unsafe function TestPath( name as String ) as std.fs.Path
	return std.fs.Path( "basically_fs_file_" + getpid( ) as String + "_" + name )
endfunction

function Check( what as String, good as Boolean )
	if not good then
		std.io.println( "wrong: {}", what )
	endif
endfunction

function Options( access as std.fs.FileAccess, disposition as std.fs.FileDisposition, append as Boolean = false ) as std.fs.OpenOptions
	var options as std.fs.OpenOptions
	options.access = access
	options.disposition = disposition
	options.append = append
	return options
endfunction

' The error that work throws, or io_error when it throws none
function Thrown( work ) as std.fs.FileSystemErrorKind
	try
		_ = work( )
	catch( e as std.fs.FileSystemError )
		return e.kind
	endtry
	return std.fs.FileSystemErrorKind.io_error
endfunction

function Text( readonly bytes as Byte[], count as Int64 ) as String
	var some = bytes.slice( 0, count )
	return std.try_decode_utf8( some ).value( )
endfunction

function Bytes( readonly text as String ) as Byte[]
	return text as Byte[]
endfunction

unsafe function Opening( readonly path as std.fs.Path )
	var missing = Thrown( function( ) std.fs.open( path, std.fs.OpenOptions( ) ) )
	Check( "open_existing of none", missing = std.fs.FileSystemErrorKind.not_found )
	scope
		var f = std.fs.open( path, Options( std.fs.FileAccess.write, std.fs.FileDisposition.create_new ) )
		f.write( "0123456789" )
	endscope
	var again = Thrown( function( ) std.fs.open( path, Options( std.fs.FileAccess.write, std.fs.FileDisposition.create_new ) ) )
	Check( "create_new of one", again = std.fs.FileSystemErrorKind.already_exists )
	scope
		var f = std.fs.open( path, Options( std.fs.FileAccess.read, std.fs.FileDisposition.open_or_create ) )
		Check( "open_or_create keeps it", f.size( ) = 10 )
	endscope
	scope
		var f = std.fs.open( path, Options( std.fs.FileAccess.write, std.fs.FileDisposition.truncate_existing ) )
		Check( "truncate_existing", f.size( ) = 0 )
	endscope
	io.write_text( path, "text" )
	scope
		var f = std.fs.open( path, Options( std.fs.FileAccess.write, std.fs.FileDisposition.create_or_truncate ) )
		Check( "create_or_truncate", f.size( ) = 0 )
	endscope

	var link = TestPath( "link" )
	_ = symlink( path.to_string( ), link.to_string( ) )
	var options as std.fs.OpenOptions
	scope
		_ = std.fs.open( link, options )
	endscope
	options.links = std.fs.LinkPolicy.no_follow
	var refused = Thrown( function( ) std.fs.open( link, options ) )
	Check( "no_follow of a link", refused = std.fs.FileSystemErrorKind.symbolic_link_loop )
	scope
		_ = std.fs.open( path, options )
	endscope
	io.delete_file( link )
endfunction

unsafe function Positions( readonly path as std.fs.Path )
	io.write_text( path, "0123456789" )
	var f = std.fs.open( path, Options( std.fs.FileAccess.read_write, std.fs.FileDisposition.open_existing ) )
	var buffer as Byte[]
	buffer.resize( 4 )
	Check( "position at the start", f.position( ) = 0 )
	Check( "read_some", f.read_some( buffer ) = 4 and Text( buffer, 4 ) = "0123" )
	Check( "position after read_some", f.position( ) = 4 )

	' A line reads all of it ahead, and what follows starts after the line
	io.write_text( path, "ab\ncdefgh" )
	Check( "seek start", f.seek( 0, std.io.SeekOrigin.start ) = 0 )
	Check( "read_line", f.read_line( ) = "ab" )
	Check( "position is not where the buffer got to", f.position( ) = 3 )
	Check( "read_some of what was read ahead", f.read_some( buffer ) = 4 and Text( buffer, 4 ) = "cdef" )
	Check( "write after reading ahead", f.write_some( Bytes( "GH" ) ) = 2 )
	Check( "written where reading got to", io.read_text( path ) = "ab\ncdefGH" )

	_ = f.seek( 0, std.io.SeekOrigin.start )
	_ = f.read_line( )
	Check( "read_some_at", f.read_some_at( 1, buffer ) = 4 and Text( buffer, 4 ) = "b\ncd" )
	Check( "read_some_at leaves the position", f.position( ) = 3 )
	Check( "write_some_at", f.write_some_at( 3, Bytes( "XY" ) ) = 2 )
	Check( "write_some_at leaves the position", f.position( ) = 3 )
	Check( "what was read ahead is read again", f.read_line( ) = "XYefGH" )
	Check( "read_some_at past the end", f.read_some_at( 100, buffer ) = 0 )

	' What is written and not yet given to the system
	_ = f.seek( 0, std.io.SeekOrigin.end )
	f.write( "++" )
	Check( "position counts what is buffered", f.position( ) = 11 )
	Check( "read_some_at of what is buffered", f.read_some_at( 9, buffer ) = 2 and Text( buffer, 2 ) = "++" )
	f.write( "--" )
	Check( "size counts what is buffered", f.size( ) = 13 and f.position( ) = 13 )
	Check( "seek from the end", f.seek( -2, std.io.SeekOrigin.end ) = 11 and f.read_text( ) = "--" )
	_ = f.seek( 2, std.io.SeekOrigin.start )
	Check( "seek from here", f.seek( 3, std.io.SeekOrigin.current ) = 5 and f.read_some( buffer ) = 4 and Text( buffer, 4 ) = "efGH" )
	var refused = false
	try
		_ = f.seek( -1, std.io.SeekOrigin.start )
	catch( e as std.fs.FileSystemError )
		refused = e.operation = std.fs.FileSystemOperation.seek
	endtry
	Check( "seek before the start", refused and f.position( ) = 9 )

	_ = f.seek( 8, std.io.SeekOrigin.start )
	f.resize( 4 )
	Check( "resize keeps the position", f.position( ) = 8 and f.size( ) = 4 )
	Check( "read past the end", f.read_some( buffer ) = 0 )
	f.write( "z" )
	Check( "write past the end leaves 0s", f.size( ) = 9 and f.read_some_at( 4, buffer ) = 4 and buffer[0] as UInt8 = 0 )

	' A file larger than 32 bits can say, which takes no room where it is 0s
	var far = 5000000000
	f.resize( far )
	Check( "write far", f.write_some_at( far, Bytes( "far" ) ) = 3 )
	Check( "a large file", f.size( ) = far + 3 and f.seek( far, std.io.SeekOrigin.start ) = far and f.read_text( ) = "far" )
	f.resize( 0 )

	_ = f.seek( 0, std.io.SeekOrigin.start )
	var none as Byte[]
	Check( "empty buffers", f.read_some( none ) = 0 and f.write_some( none ) = 0 )
	f.write( "data" )
	f.sync( )
	f.sync_data( )
	f.close( )
	Check( "synced", io.read_text( path ) = "data" )
endfunction

unsafe function Appending( readonly path as std.fs.Path )
	io.write_text( path, "start" )
	var f = std.fs.open( path, Options( std.fs.FileAccess.read_write, std.fs.FileDisposition.open_existing, true ) )
	f.write( "+one" )
	Check( "position of an append", f.position( ) = 9 )
	_ = f.seek( 0, std.io.SeekOrigin.start )
	Check( "write_some appends after a seek", f.write_some( Bytes( "+two" ) ) = 4 )
	var refused = Thrown( function( ) f.write_some_at( 0, Bytes( "no" ) ) )
	Check( "write_some_at of an append", refused = std.fs.FileSystemErrorKind.unsupported_operation )
	var buffer as Byte[]
	buffer.resize( 5 )
	Check( "read_some_at of an append", f.read_some_at( 0, buffer ) = 5 and Text( buffer, 5 ) = "start" )
	f.close( )
	Check( "appended", io.read_text( path ) = "start+one+two" )
endfunction

' A pipe has no position
unsafe function Pipe( readonly path as std.fs.Path )
	_ = mkfifo( path.to_string( ), 384 as UInt32 )
	var f = std.fs.open( path, Options( std.fs.FileAccess.read_write, std.fs.FileDisposition.open_existing ) )
	var position = Thrown( function( ) f.position( ) )
	var seek = Thrown( function( ) f.seek( 0, std.io.SeekOrigin.start ) )
	var size = Thrown( function( ) f.size( ) )
	var resize = std.fs.FileSystemErrorKind.io_error
	try
		f.resize( 0 )
	catch( e as std.fs.FileSystemError )
		resize = e.kind
	endtry
	var buffer as Byte[]
	buffer.resize( 8 )
	var at = Thrown( function( ) f.read_some_at( 0, buffer ) )
	Check( "a pipe has no position", position = std.fs.FileSystemErrorKind.unsupported_operation and seek = position and size = position and resize = position and at = position )

	f.write( "one\ntwo\n" )
	Check( "a line of a pipe", f.read_line( ) = "one" )
	Check( "write with input buffered", f.write_some( Bytes( "three\n" ) ) = 6 )
	Check( "read_some gives what is buffered first", f.read_some( buffer ) = 4 and Text( buffer, 4 ) = "two\n" )
	Check( "read_some does not wait for a full buffer", f.read_some( buffer ) = 6 and Text( buffer, 6 ) = "three\n" )
endfunction

' Each function of std.io that takes a Path, with a name that is not UTF-8
unsafe function Paths( )
	' In the test's directory, so one that runs at the same time needs its own
	var units = ( "basically_fs_file_" + getpid( ) as String + "_raw_" ) as Byte[]
	units.append( 255u8 as Byte )
	var raw = std.fs.Path( std.CString( units ) )
	io.write_text( raw, "one" )
	io.append_text( raw, " two" )
	Check( "a name that is not UTF-8", io.read_text( raw ) = "one two" )
	io.write_bytes( raw, Bytes( "three" ) )
	Check( "bytes", io.read_bytes( raw ).size( ) = 5 and io.file_exists( raw ) )
	scope
		var f = io.open_append( raw )
		f.write( "!" )
	endscope
	scope
		var f = io.open_read( raw )
		Check( "open_read", f.read_text( ) = "three!" )
	endscope
	io.delete_file( raw )
	Check( "deleted", not io.file_exists( raw ) )
	var missing = Thrown( function( ) io.read_text( raw ) )
	Check( "the error of a Path", missing = std.fs.FileSystemErrorKind.not_found )
endfunction

unsafe function Main( ) as Int32
	var path = TestPath( "file" )
	Opening( path )
	Positions( path )
	Appending( path )
	var pipe = TestPath( "pipe" )
	Pipe( pipe )
	Paths( )
	io.delete_file( pipe )
	io.delete_file( path )
	std.io.println( "done" )
	return 0
endfunction

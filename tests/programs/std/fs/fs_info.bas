' EXPECT: exit 0
' OUTPUT: done
' std.fs.get_info and what is built on it.  A line is printed for what is wrong.
' The files' names have the process id in them, as the test can run more than
' once at the same time
import std.fs
import std.time

alias io = std.io

declare function getpid lib "c" ( ) as Int32
declare function mkfifo lib "c" ( path as std.CString, mode as UInt32 ) as Int32
declare function chmod lib "c" ( path as std.CString, mode as UInt32 ) as Int32
declare function link lib "c" ( existing as std.CString, name as std.CString ) as Int32
declare function symlink lib "c" ( target as std.CString, name as std.CString ) as Int32
declare function geteuid lib "c" ( ) as UInt32

function Check( what as String, good as Boolean )
	if not good then
		std.io.println( "wrong: {}", what )
	endif
endfunction

' The error that asking about path throws, or io_error when it throws none
function Refused( readonly path as String ) as std.fs.FileSystemErrorKind
	try
		_ = std.fs.get_info( path )
	catch( e as std.fs.FileSystemError )
		if e.operation = std.fs.FileSystemOperation.get_info then
			return e.kind
		endif
	endtry
	return std.fs.FileSystemErrorKind.io_error
endfunction

unsafe function Files( readonly base as String )
	var path = base + "file"
	Check( "not there", not std.fs.exists( path ) and not std.fs.try_get_info( path ).has_value( ) )
	Check( "not a file or a directory", not std.fs.is_file( path ) and not std.fs.is_directory( path ) and not std.fs.is_symbolic_link( path ) )
	Check( "get_info of none", Refused( path ) = std.fs.FileSystemErrorKind.not_found )
	Check( "the empty path", not std.fs.exists( "" ) )

	var before = std.time.now( std.time.SystemClock )
	io.write_text( path, "0123456789" )
	var info = std.fs.get_info( std.fs.Path( path ) )
	Check( "a file", info.type = std.fs.FileType.regular_file and std.fs.is_file( path ) and std.fs.exists( std.CString( path ) ) )
	Check( "size", info.size.value( ) = 10 )
	Check( "links", info.hard_link_count.value( ) = 1 )
	var hour = std.time.seconds( 3600 )
	var since = info.modified.value( ).time_since_epoch( ) - before.time_since_epoch( )
	Check( "modified", since < hour and since > -hour )
	Check( "other times", info.accessed.has_value( ) and info.status_changed.has_value( ) )
	_ = chmod( path, 384 as UInt32 )
	Check( "permissions", std.fs.get_info( path ).permissions.value( ).mode = 384 as Int32 )
	Check( "a name under a file", Refused( path + "/x" ) = std.fs.FileSystemErrorKind.not_directory )

	var other = base + "other"
	io.write_text( other, "" )
	Check( "two files", not std.fs.same_file( path, other ) )
	io.delete_file( other )
	var missing = false
	try
		_ = std.fs.same_file( path, other )
	catch( e as std.fs.FileSystemError )
		missing = e.kind = std.fs.FileSystemErrorKind.not_found
	endtry
	Check( "same_file of none", missing )
	_ = link( path, other )
	Check( "a hard link", std.fs.same_file( path, other ) and std.fs.get_info( other ).hard_link_count.value( ) = 2 )
	io.delete_file( other )

	' An open file is asked about, not its name
	var f = io.open_read( path )
	var open = std.fs.get_info( f )
	Check( "of an open file", open.size.value( ) = 10 and open.identity.value( ) = info.identity.value( ) )
	io.delete_file( path )
	Check( "of a file that was removed", std.fs.get_info( f ).size.value( ) = 10 and std.fs.get_info( f ).hard_link_count.value( ) = 0 )
	f.close( )

	var out = io.open_write( path )
	out.write( "buffered" )
	Check( "what is buffered is not counted", std.fs.get_info( out ).size.value( ) = 0 )
	Check( "size counts it", out.size( ) = 8 and std.fs.get_info( out ).size.value( ) = 8 )
	out.resize( 1000000 )
	Check( "a sparse file", std.fs.get_info( path ).size.value( ) = 1000000 )
	out.close( )
	io.delete_file( path )
endfunction

unsafe function Others( readonly base as String )
	var directory = base + "directory"
	std.fs.create_directory( directory )
	var info = std.fs.get_info( directory )
	Check( "a directory", info.type = std.fs.FileType.directory and std.fs.is_directory( directory ) and not std.fs.is_file( directory ) )
	Check( "a directory has no size", not info.size.has_value( ) )

	var name = base + "link"
	_ = symlink( directory, name )
	Check( "a link is followed", std.fs.is_directory( name ) and std.fs.same_file( name, directory ) )
	Check( "a link", std.fs.is_symbolic_link( name ) )
	var itself = std.fs.get_info( name, std.fs.LinkPolicy.no_follow )
	Check( "the link itself", itself.type = std.fs.FileType.symbolic_link and itself.size.value( ) = directory.code_units( ).size( ) )

	var inside = directory + "/x"
	io.write_text( inside, "" )
	_ = chmod( directory, 0 as UInt32 )
	if geteuid( ) <> 0 as UInt32 then
		Check( "no permission", Refused( inside ) = std.fs.FileSystemErrorKind.permission_denied )
	endif
	_ = chmod( directory, 448 as UInt32 )
	io.delete_file( inside )
	std.fs.remove_directory( directory )

	Check( "a link to nothing", not std.fs.exists( name ) and std.fs.is_symbolic_link( name ) )
	io.delete_file( name )
	_ = symlink( name, name )
	Check( "a link to itself", Refused( name ) = std.fs.FileSystemErrorKind.symbolic_link_loop )
	io.delete_file( name )

	var pipe = base + "pipe"
	_ = mkfifo( pipe, 384 as UInt32 )
	Check( "a pipe", std.fs.get_info( pipe ).type = std.fs.FileType.pipe )
	io.delete_file( pipe )
	Check( "a device", std.fs.get_info( "/dev/null" ).type = std.fs.FileType.character_device )
endfunction

unsafe function Main( ) as Int32
	var base = "basically_fs_info_" + getpid( ) as String + "_"
	Files( base )
	Others( base )
	std.io.println( "done" )
	return 0
endfunction

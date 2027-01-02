' EXPECT: exit 0
' OUTPUT: done
' Making, removing and renaming with std.fs.  A line is printed for what is
' wrong.  The names have the process id in them, as the test can run more than
' once at the same time
import std.fs

alias io = std.io

declare function getpid lib "c" ( ) as Int32
declare function symlink lib "c" ( target as std.CString, name as std.CString ) as Int32

function Check( what as String, good as Boolean )
	if not good then
		std.io.println( "wrong: {}", what )
	endif
endfunction

' The kind of the error that work throws, or io_error when it throws none
function Kind( work ) as std.fs.FileSystemErrorKind
	try
		_ = work( )
	catch( e as std.fs.FileSystemError )
		return e.kind
	endtry
	return std.fs.FileSystemErrorKind.io_error
endfunction

function Create( readonly path as std.fs.Path ) as Boolean
	std.fs.create_directory( path )
	return true
endfunction

function RemoveFile( readonly path as std.fs.Path ) as Boolean
	std.fs.remove_file( path )
	return true
endfunction

function RemoveDirectory( readonly path as std.fs.Path ) as Boolean
	std.fs.remove_directory( path )
	return true
endfunction

function Rename( readonly source as std.fs.Path, readonly destination as std.fs.Path ) as Boolean
	std.fs.rename( source, destination )
	return true
endfunction

function Replace( readonly source as std.fs.Path, readonly destination as std.fs.Path ) as Boolean
	std.fs.replace( source, destination )
	return true
endfunction

unsafe function Directories( readonly root as std.fs.Path )
	var directory = root.join( "directory" )
	std.fs.create_directory( directory )
	Check( "made", std.fs.is_directory( directory ) )
	Check( "made twice", Kind( function( ) Create( directory ) ) = std.fs.FileSystemErrorKind.already_exists )
	Check( "made in none", Kind( function( ) Create( root.join( "none/x" ) ) ) = std.fs.FileSystemErrorKind.not_found )

	var file = directory.join( "file" )
	io.write_text( file, "x" )
	Check( "made over a file", Kind( function( ) Create( file ) ) = std.fs.FileSystemErrorKind.already_exists )
	Check( "made under a file", Kind( function( ) Create( file.join( "x" ) ) ) = std.fs.FileSystemErrorKind.not_directory )
	Check( "not empty", Kind( function( ) RemoveDirectory( directory ) ) = std.fs.FileSystemErrorKind.directory_not_empty )
	Check( "not empty, if it is there", Kind( function( ) std.fs.remove_directory_if_exists( directory ) ) = std.fs.FileSystemErrorKind.directory_not_empty )
	Check( "a directory as a file", Kind( function( ) RemoveFile( directory ) ) = std.fs.FileSystemErrorKind.is_directory )
	Check( "a directory as a file, if", Kind( function( ) std.fs.remove_file_if_exists( directory ) ) = std.fs.FileSystemErrorKind.is_directory )
	Check( "a file as a directory", Kind( function( ) RemoveDirectory( file ) ) = std.fs.FileSystemErrorKind.not_directory )
	Check( "a file as a directory, if", Kind( function( ) std.fs.remove_directory_if_exists( file ) ) = std.fs.FileSystemErrorKind.not_directory )
	Check( "under a file", Kind( function( ) std.fs.remove_file_if_exists( file.join( "x" ) ) ) = std.fs.FileSystemErrorKind.not_directory )

	std.fs.remove_file( file )
	Check( "removed", not std.fs.exists( file ) )
	Check( "removed twice", Kind( function( ) RemoveFile( file ) ) = std.fs.FileSystemErrorKind.not_found )
	Check( "a file that is not there", not std.fs.remove_file_if_exists( file ) )
	Check( "in a directory that is not there", not std.fs.remove_file_if_exists( root.join( "none/x" ) ) )
	Check( "the empty path", not std.fs.remove_file_if_exists( "" ) )
	io.write_text( file, "x" )
	Check( "a file that is there", std.fs.remove_file_if_exists( file ) )
	std.fs.remove_directory( directory )
	Check( "a directory that is not there", not std.fs.remove_directory_if_exists( directory ) )
	Check( "removed a directory twice", Kind( function( ) RemoveDirectory( directory ) ) = std.fs.FileSystemErrorKind.not_found )
	std.fs.create_directory( directory )
	Check( "a directory that is there", std.fs.remove_directory_if_exists( directory ) )

	var link = root.join( "link" )
	std.fs.create_directory( directory )
	_ = symlink( "directory", link.to_string( ) )
	Check( "a link as a directory", Kind( function( ) RemoveDirectory( link ) ) = std.fs.FileSystemErrorKind.not_directory )
	std.fs.remove_file( link )
	Check( "the link and not what it names", not std.fs.is_symbolic_link( link ) and std.fs.is_directory( directory ) )
	_ = symlink( "nothing", link.to_string( ) )
	Check( "a link to nothing", std.fs.remove_file_if_exists( link ) and not std.fs.is_symbolic_link( link ) )
	std.fs.remove_directory( directory )
endfunction

unsafe function Names( readonly root as std.fs.Path )
	var one = root.join( "one" )
	var two = root.join( "two" )
	io.write_text( one, "one" )
	std.fs.rename( one, two )
	Check( "renamed", not std.fs.exists( one ) and io.read_text( two ) = "one" )
	io.write_text( one, "new" )
	Check( "rename over", Kind( function( ) Rename( one, two ) ) = std.fs.FileSystemErrorKind.already_exists )
	Check( "both are left", io.read_text( one ) = "new" and io.read_text( two ) = "one" )
	Check( "rename to itself", Kind( function( ) Rename( one, one ) ) = std.fs.FileSystemErrorKind.already_exists )
	var both = false
	try
		std.fs.rename( one, two )
	catch( e as std.fs.FileSystemError )
		both = e.operation = std.fs.FileSystemOperation.rename and e.source = one.to_display_string( ) and e.destination = two.to_display_string( )
	endtry
	Check( "the error has both", both )
	std.fs.replace( one, two )
	Check( "replaced", not std.fs.exists( one ) and io.read_text( two ) = "new" )
	Check( "rename of none", Kind( function( ) Rename( one, root.join( "three" ) ) ) = std.fs.FileSystemErrorKind.not_found )
	Check( "replace of none", Kind( function( ) Replace( one, two ) ) = std.fs.FileSystemErrorKind.not_found )

	var link = root.join( "link" )
	_ = symlink( "nothing", link.to_string( ) )
	Check( "a link to nothing takes the name", Kind( function( ) Rename( two, link ) ) = std.fs.FileSystemErrorKind.already_exists )
	std.fs.replace( two, link )
	Check( "a link is replaced, not followed", std.fs.is_file( link ) and not std.fs.is_symbolic_link( link ) and not std.fs.exists( root.join( "nothing" ) ) )

	var full = root.join( "full" )
	var empty = root.join( "empty" )
	std.fs.create_directory( full )
	std.fs.create_directory( empty )
	io.write_text( full.join( "x" ), "x" )
	Check( "a file over a directory", Kind( function( ) Replace( link, empty ) ) = std.fs.FileSystemErrorKind.is_directory )
	Check( "a directory over a file", Kind( function( ) Replace( empty, link ) ) = std.fs.FileSystemErrorKind.not_directory )
	Check( "over a directory that is not empty", Kind( function( ) Replace( empty, full ) ) = std.fs.FileSystemErrorKind.directory_not_empty )
	Check( "into itself", Kind( function( ) Rename( full, full.join( "inside" ) ) ) = std.fs.FileSystemErrorKind.io_error )
	std.fs.replace( full, empty )
	Check( "a directory over an empty one", not std.fs.exists( full ) and std.fs.is_file( empty.join( "x" ) ) )
	Check( "another file system", Kind( function( ) Rename( link, std.fs.Path( "/proc/basically" ) ) ) = std.fs.FileSystemErrorKind.cross_device )

	std.fs.remove_file( empty.join( "x" ) )
	std.fs.remove_directory( empty )
	std.fs.remove_file( link )
endfunction

' Gives 1 when from got the name
function Take( readonly name as std.fs.Path, readonly from as std.fs.Path ) as Int64
	try
		std.fs.rename( from, name )
	catch( e as std.fs.FileSystemError )
		_ = e
		return 0
	endtry
	return 1
endfunction

unsafe function Main( ) as Int32
	var here = std.fs.current_directory( )
	Check( "the current directory", here.is_absolute( ) and std.fs.same_file( here, "." ) )

	var root = here.join( "basically_fs_mutate_" + getpid( ) as String )
	std.fs.create_directory( root )
	Directories( root )
	Names( root )
	var taken = root.join( "taken" )
	var won = 0
	for n = 0 to 20
		var from = root.join( "from" + n as String )
		io.write_text( from, "" )
		won = won + Take( taken, from )
	next
	Check( "one takes a name", won = 1 )
	foreach entry in std.fs.entries( root )
		std.fs.remove_file( root.join( entry.name( ) ) )
	next
	std.fs.remove_directory( root )
	std.io.println( "done" )
	return 0
endfunction

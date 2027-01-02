' EXPECT: exit 0
' OUTPUT: done
' std.fs.entries.  A line is printed for what is wrong.  The directory's name
' has the process id in it, as the test can run more than once at the same time
import std.fs
import std.hash_map

declare function getpid lib "c" ( ) as Int32
declare function symlink lib "c" ( target as std.CString, name as std.CString ) as Int32

function Check( what as String, good as Boolean )
	if not good then
		std.io.println( "wrong: {}", what )
	endif
endfunction

function Refused( readonly path as String ) as std.fs.FileSystemErrorKind
	try
		_ = std.fs.entries( path )
	catch( e as std.fs.FileSystemError )
		if e.operation = std.fs.FileSystemOperation.list then
			return e.kind
		endif
	endtry
	return std.fs.FileSystemErrorKind.io_error
endfunction

' How many names there are
function Count( readonly path as std.fs.Path ) as Int64
	var count = 0
	foreach entry in std.fs.entries( path )
		_ = entry
		count = count + 1
	next
	return count
endfunction

' The first name, leaving the loop with more to read
function First( readonly path as std.fs.Path ) as Boolean
	foreach entry in std.fs.entries( path )
		_ = entry
		return true
	next
	return false
endfunction

unsafe function Main( ) as Int32
	var root = std.fs.Path( "basically_fs_entries_" + getpid( ) as String )
	Check( "none", Refused( root.to_string( ) ) = std.fs.FileSystemErrorKind.not_found )
	Check( "the empty path", Refused( "" ) = std.fs.FileSystemErrorKind.not_found )
	std.fs.create_directory( root.to_string( ) )
	Check( "empty", Count( root ) = 0 )

	var file = root.join( "file" )
	var directory = root.join( "directory" )
	var link = root.join( "link" )
	var dots = root.join( "..." )
	var bytes = root.to_string( ) + "/raw"
	var units = bytes as Byte[]
	units.append( 255u8 as Byte )
	var raw = std.fs.Path( std.CString( units ) )
	std.io.write_text( file, "x" )
	std.io.write_text( dots, "" )
	std.io.write_text( raw, "raw" )
	std.fs.create_directory( directory.to_string( ) )
	_ = symlink( "directory", link.to_string( ) )

	Check( "a file", Refused( file.to_string( ) ) = std.fs.FileSystemErrorKind.not_directory )
	Check( "count", Count( root ) = 5 and Count( link ) = 0 )

	var types as std.HashMap( of std.fs.Path, std.fs.FileType )
	var names as std.fs.DirectoryEntry[]
	foreach entry in std.fs.entries( root )
		var full = root.join( entry.name( ) )
		Check( "each name is of a file", std.fs.try_get_info( full, std.fs.LinkPolicy.no_follow ).has_value( ) )
		if entry.type_hint( ).has_value( ) then
			types[full] = entry.type_hint( ).value( )
		endif
		names.append( entry )
	next
	Check( "entries stay after the range goes on", names.size( ) = 5 and not ( names[0].name( ).to_display_string( ) = names[1].name( ).to_display_string( ) ) )
	if types.size( ) > 0 then
		Check( "a hint of a file", types[file] = std.fs.FileType.regular_file and types[raw] = std.fs.FileType.regular_file )
		Check( "a hint of a directory", types[directory] = std.fs.FileType.directory )
		Check( "a link is not followed", types[link] = std.fs.FileType.symbolic_link )
	endif
	Check( "a name that is not UTF-8", std.io.read_text( raw ) = "raw" )

	var range = std.fs.entries( root )
	Check( "has_more does not skip", range.has_more( ) and range.has_more( ) )
	var count = 0
	while range.has_more( )
		_ = range.has_more( )
		_ = range.pull( )
		count = count + 1
	wend
	Check( "all of them", count = 5 and not range.has_more( ) and not range.has_more( ) )
	range.close( )
	range.close( )

	var pulled = std.fs.entries( root )
	for n = 0 to 5
		_ = pulled.pull( )
	next
	Check( "pull without has_more", not pulled.has_more( ) )

	' Ending early closes the directory, or the process would run out of them
	for n = 0 to 3000
		_ = First( root )
	next
	Check( "early exits", First( root ) )

	std.io.delete_file( file )
	std.io.delete_file( dots )
	std.io.delete_file( raw )
	std.io.delete_file( link )
	std.fs.remove_directory( directory.to_string( ) )
	std.fs.remove_directory( root.to_string( ) )
	std.io.println( "done" )
	return 0
endfunction

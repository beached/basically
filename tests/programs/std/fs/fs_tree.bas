' EXPECT: exit 0
' OUTPUT: done
' Directories above and below, links, copies and moves.  A line is printed for
' what is wrong.  The names have the process id in them, as the test can run
' more than once at the same time.  Everything that is removed is in a
' directory that the test makes; the refusal to remove the root is not tried
import std.fs

alias io = std.io

declare function getpid lib "c" ( ) as Int32
declare function mkfifo lib "c" ( path as std.CString, mode as UInt32 ) as Int32
declare function chmod lib "c" ( path as std.CString, mode as UInt32 ) as Int32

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

function Directories( readonly path as std.fs.Path ) as Boolean
	std.fs.create_directories( path )
	return true
endfunction

function RemoveTree( readonly path as std.fs.Path ) as Boolean
	std.fs.remove_tree( path )
	return true
endfunction

function CopyFile( readonly source as std.fs.Path, readonly destination as std.fs.Path ) as Boolean
	std.fs.copy_file( source, destination )
	return true
endfunction

function CopyTree( readonly source as std.fs.Path, readonly destination as std.fs.Path ) as Boolean
	std.fs.copy_tree( source, destination )
	return true
endfunction

function Move( readonly source as std.fs.Path, readonly destination as std.fs.Path ) as Boolean
	std.fs.move( source, destination )
	return true
endfunction

function Count( readonly path as std.fs.Path ) as Int64
	var count = 0
	foreach entry in std.fs.entries( path )
		_ = entry
		count = count + 1
	next
	return count
endfunction

function Mode( readonly path as std.fs.Path ) as Int32
	return std.fs.get_info( path ).permissions.value( ).mode
endfunction

' A tree with a file, a directory, and links that lead outside it
unsafe function Fill( readonly tree as std.fs.Path, readonly outside as std.fs.Path )
	std.fs.create_directories( tree.join( "a/b" ) )
	io.write_text( tree.join( "file" ), "one" )
	io.write_text( tree.join( "a/b/deep" ), "two" )
	std.fs.create_symbolic_link( outside, tree.join( "a/out" ) )
	std.fs.create_symbolic_link( "../file", tree.join( "a/near" ) )
	std.fs.create_symbolic_link( "nothing", tree.join( "a/broken" ) )
endfunction

unsafe function Making( readonly root as std.fs.Path )
	var deep = root.join( "x/y/z" )
	std.fs.create_directories( deep )
	Check( "all made", std.fs.is_directory( deep ) )
	std.fs.create_directories( deep )
	std.fs.create_directories( root.join( "x/w/" ) )
	Check( "with a / at the end", std.fs.is_directory( root.join( "x/w" ) ) )
	Check( "if missing", not std.fs.create_directory_if_missing( deep ) and std.fs.create_directory_if_missing( root.join( "x/new" ) ) )
	var file = root.join( "x/file" )
	io.write_text( file, "x" )
	Check( "a file in the way", Kind( function( ) std.fs.create_directory_if_missing( file ) ) = std.fs.FileSystemErrorKind.already_exists )
	Check( "under a file", Kind( function( ) Directories( file.join( "a/b" ) ) ) = std.fs.FileSystemErrorKind.not_directory )
	std.fs.remove_tree( root.join( "x" ) )
	Check( "removed", not std.fs.exists( root.join( "x" ) ) )
endfunction

unsafe function Removing( readonly root as std.fs.Path )
	var outside = root.join( "outside" )
	std.fs.create_directory( outside )
	io.write_text( outside.join( "kept" ), "kept" )
	var tree = root.join( "tree" )
	Fill( tree, outside )
	std.fs.create_symbolic_link( outside, root.join( "link" ) )
	' A link with a / at the end is still the link
	std.fs.remove_tree( std.fs.Path( root.join( "link" ).to_string( ) + "/" ) )
	Check( "a link alone", not std.fs.is_symbolic_link( root.join( "link" ) ) and std.fs.is_file( outside.join( "kept" ) ) )
	std.fs.remove_tree( tree )
	Check( "a tree", not std.fs.exists( tree ) )
	Check( "not what its links name", io.read_text( outside.join( "kept" ) ) = "kept" )
	Check( "none", Kind( function( ) RemoveTree( tree ) ) = std.fs.FileSystemErrorKind.not_found )
	Check( ".", Kind( function( ) RemoveTree( outside.join( "." ) ) ) = std.fs.FileSystemErrorKind.invalid_path )
	Check( "..", Kind( function( ) RemoveTree( outside.join( ".." ) ) ) = std.fs.FileSystemErrorKind.invalid_path )
	Check( "nothing was emptied", std.fs.is_file( outside.join( "kept" ) ) )
	std.fs.remove_tree( outside.join( "kept" ) )
	std.fs.remove_tree( outside )
endfunction

unsafe function Links( readonly root as std.fs.Path )
	var file = root.join( "file" )
	io.write_text( file, "text" )
	var soft = root.join( "soft" )
	var hard = root.join( "hard" )
	std.fs.create_symbolic_link( "file", soft )
	std.fs.create_hard_link( file, hard )
	Check( "what a link says", std.fs.read_link( soft ).to_string( ) = "file" )
	Check( "a hard link", std.fs.same_file( file, hard ) and not std.fs.is_symbolic_link( hard ) )
	Check( "not a link", Kind( function( ) std.fs.read_link( file ) ) = std.fs.FileSystemErrorKind.io_error )
	var refused = false
	try
		std.fs.create_hard_link( file, hard )
	catch( e as std.fs.FileSystemError )
		refused = e.kind = std.fs.FileSystemErrorKind.already_exists and e.operation = std.fs.FileSystemOperation.link and e.destination = hard.to_display_string( )
	endtry
	Check( "the error of a link", refused )
	var resolved = std.fs.resolve_existing( soft )
	Check( "resolved", resolved.is_absolute( ) and resolved = std.fs.resolve_existing( file ) )
	Check( "resolve none", Kind( function( ) std.fs.resolve_existing( root.join( "none" ) ) ) = std.fs.FileSystemErrorKind.not_found )
	Check( "absolute", std.fs.absolute( "x/../y" ) = std.fs.current_directory( ).join( "x/../y" ) and std.fs.absolute( "/a" ) = std.fs.Path( "/a" ) )
	Check( "absolute of nothing", Kind( function( ) std.fs.absolute( "" ) ) = std.fs.FileSystemErrorKind.invalid_path )

	var before = std.fs.current_directory( )
	std.fs.set_current_directory( root )
	Check( "changed", io.read_text( "file" ) = "text" and std.fs.same_file( ".", root ) )
	std.fs.set_current_directory( before )
	Check( "changed back", std.fs.current_directory( ) = before )
	std.fs.remove_file( soft )
	std.fs.remove_file( hard )
	std.fs.remove_file( file )
endfunction

unsafe function Copying( readonly root as std.fs.Path )
	var one = root.join( "one" )
	var two = root.join( "two" )
	var bytes as Byte[]
	for n = 0 to 200001
		bytes.append( ( n % 251 ) as UInt8 as Byte )
	next
	io.write_bytes( one, bytes )
	_ = chmod( one.to_string( ), 320 as UInt32 )
	std.fs.copy_file( one, two )
	var copied = io.read_bytes( two )
	var same = copied.size( ) = bytes.size( )
	for n = 0 to copied.size( )
		same = same and copied[n] as UInt8 = bytes[n] as UInt8
	next
	Check( "the bytes", same )
	Check( "the permissions", Mode( two ) = 320 as Int32 )

	var other = root.join( "other" )
	io.write_text( other, "other" )
	Check( "not over a file", Kind( function( ) CopyFile( other, two ) ) = std.fs.FileSystemErrorKind.already_exists )
	Check( "which is left", io.read_bytes( two ).size( ) = bytes.size( ) )
	var options as std.fs.CopyOptions
	options.overwrite = true
	std.fs.copy_file( other, two, options )
	Check( "over a file", io.read_text( two ) = "other" )
	std.fs.copy_file( two, two, options )
	Check( "over itself", io.read_text( two ) = "other" )
	Check( "of none", Kind( function( ) CopyFile( root.join( "none" ), root.join( "three" ) ) ) = std.fs.FileSystemErrorKind.not_found )
	Check( "of a directory", Kind( function( ) CopyFile( root, root.join( "three" ) ) ) = std.fs.FileSystemErrorKind.is_directory )
	var pipe = root.join( "pipe" )
	_ = mkfifo( pipe.to_string( ), 384 as UInt32 )
	Check( "of a pipe", Kind( function( ) CopyFile( pipe, root.join( "three" ) ) ) = std.fs.FileSystemErrorKind.unsupported_operation )
	std.fs.remove_file( pipe )
	Check( "nothing is left of what failed", Count( root ) = 3 )
	std.fs.remove_file( one )
	std.fs.remove_file( two )
	std.fs.remove_file( other )

	var outside = root.join( "outside" )
	std.fs.create_directory( outside )
	var tree = root.join( "tree" )
	var copy = root.join( "copy" )
	Fill( tree, outside )
	std.fs.copy_tree( tree, copy )
	Check( "a tree", io.read_text( copy.join( "file" ) ) = "one" and io.read_text( copy.join( "a/b/deep" ) ) = "two" )
	Check( "links stay links", std.fs.read_link( copy.join( "a/out" ) ) = outside and std.fs.read_link( copy.join( "a/near" ) ).to_string( ) = "../file" and std.fs.is_symbolic_link( copy.join( "a/broken" ) ) )
	Check( "not over a directory", Kind( function( ) CopyTree( tree, copy ) ) = std.fs.FileSystemErrorKind.already_exists )
	io.write_text( tree.join( "file" ), "changed" )
	std.fs.copy_tree( tree, copy, options )
	Check( "into a tree", io.read_text( copy.join( "file" ) ) = "changed" )
	Check( "into itself", Kind( function( ) CopyTree( tree, tree.join( "a/inside" ) ) ) = std.fs.FileSystemErrorKind.invalid_path )
	Check( "onto itself", Kind( function( ) std.fs.copy_tree( tree, tree, options ) ) = std.fs.FileSystemErrorKind.invalid_path )
	Check( "nothing was made", not std.fs.exists( tree.join( "a/inside" ) ) )
	Check( "a file is no tree", Kind( function( ) CopyTree( tree.join( "file" ), root.join( "three" ) ) ) = std.fs.FileSystemErrorKind.not_directory )

	' A link in the destination is not written through
	var elsewhere = root.join( "elsewhere" )
	std.fs.create_directory( elsewhere )
	std.fs.remove_tree( copy.join( "a" ) )
	std.fs.create_symbolic_link( elsewhere, copy.join( "a" ) )
	Check( "a link for a directory", Kind( function( ) std.fs.copy_tree( tree, copy, options ) ) = std.fs.FileSystemErrorKind.already_exists )
	Check( "nothing went through it", Count( elsewhere ) = 0 )
	std.fs.remove_tree( elsewhere )

	var moved = root.join( "moved" )
	Check( "not moved over", Kind( function( ) Move( tree, copy ) ) = std.fs.FileSystemErrorKind.already_exists )
	std.fs.move( tree, moved )
	Check( "moved", not std.fs.exists( tree ) and io.read_text( moved.join( "file" ) ) = "changed" )
	std.fs.remove_tree( moved )
	std.fs.remove_tree( copy )
	std.fs.remove_tree( outside )
endfunction

' /dev/shm is a file system of its own, where a move is a copy
unsafe function Across( readonly root as std.fs.Path )
	if not std.fs.is_directory( "/dev/shm" ) then
		return
	endif
	var far = std.fs.Path( "/dev/shm/basically_fs_tree_" + getpid( ) as String )
	std.fs.create_directory( far )
	var tree = far.join( "tree" )
	Fill( tree, root )
	var here = root.join( "here" )
	std.fs.move( tree, here )
	Check( "a tree moved across", not std.fs.exists( tree ) and io.read_text( here.join( "a/b/deep" ) ) = "two" and std.fs.is_symbolic_link( here.join( "a/broken" ) ) )
	std.fs.move( here.join( "file" ), far.join( "file" ) )
	Check( "a file moved across", io.read_text( far.join( "file" ) ) = "one" and not std.fs.exists( here.join( "file" ) ) )
	std.fs.move( here.join( "a/broken" ), far.join( "broken" ) )
	Check( "a link moved across", std.fs.read_link( far.join( "broken" ) ).to_string( ) = "nothing" )
	io.write_text( here.join( "taken" ), "here" )
	Check( "not over what is there", Kind( function( ) Move( far.join( "file" ), here.join( "taken" ) ) ) = std.fs.FileSystemErrorKind.already_exists )
	Check( "both are left", io.read_text( far.join( "file" ) ) = "one" and io.read_text( here.join( "taken" ) ) = "here" )
	std.fs.remove_tree( here )
	std.fs.remove_tree( far )
endfunction

unsafe function Main( ) as Int32
	var root = std.fs.absolute( "basically_fs_tree_" + getpid( ) as String )
	std.fs.create_directory( root )
	Making( root )
	Removing( root )
	Links( root )
	Copying( root )
	Across( root )
	Check( "nothing left", Count( root ) = 0 )
	std.fs.remove_directory( root )
	std.io.println( "done" )
	return 0
endfunction

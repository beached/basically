' PROVIDES: std.fs.open std.fs.OpenOptions std.fs.FileAccess std.fs.FileDisposition std.fs.LinkPolicy
' ----------------------------------------------------------------------------
' Opening files by path
' ----------------------------------------------------------------------------
' The File that is opened is std.io.File, which is in the prelude.  Here are the
' choices there are in opening one, and std.io's functions for a std.fs.Path

namespace std.fs
	enum FileAccess
		read
		write
		read_write
	endenum

	' What is done with a file that is there, and when there is none
	enum FileDisposition
		' Opens the file, which has to be there
		open_existing
		' Makes the file, which must not be there
		create_new
		' Opens the file, and makes it when there is none
		open_or_create
		' The same, and makes it empty
		create_or_truncate
		' Opens the file, which has to be there, and makes it empty
		truncate_existing
	endenum

	' What is done when the last name of a path is a symbolic link
	enum LinkPolicy
		follow
		' Opening fails
		no_follow
	endenum

	class OpenOptions
		var access = std.fs.FileAccess.read
		var disposition = std.fs.FileDisposition.open_existing
		' Every write goes at the end of the file
		var append = false
		var links = std.fs.LinkPolicy.follow
	endclass

	' Opens the file of a path, which is a std.fs.Path, a String, a
	' std.CString or a std.CStringView
	function open( readonly path, readonly options as std.fs.OpenOptions ) as std.io.File where std.fs.private.is_path_like( std.refl.typeof( path ) )
		var name = std.fs.Path( path )
		var access = 0 as Int32
		switch options.access
		case std.fs.FileAccess.read
			access = 0 as Int32
		case std.fs.FileAccess.write
			access = 1 as Int32
		case std.fs.FileAccess.read_write
			access = 2 as Int32
		endswitch
		var writes = options.access <> std.fs.FileAccess.read

		var create = false
		var exclusive = false
		var truncate = false
		switch options.disposition
		case std.fs.FileDisposition.open_existing
			create = false
		case std.fs.FileDisposition.create_new
			create = true
			exclusive = true
		case std.fs.FileDisposition.open_or_create
			create = true
		case std.fs.FileDisposition.create_or_truncate
			create = true
			truncate = true
		case std.fs.FileDisposition.truncate_existing
			truncate = true
		endswitch
		if not writes and ( truncate or options.append ) then
			precondition_violation( "a file opened only to read cannot be made empty or appended to" )
		endif

		var flags = __NativeOpenFlags( access, create, exclusive, truncate, options.append, options.links = std.fs.LinkPolicy.no_follow )
		var shown = name.to_display_string( )
		if flags < 0 as Int32 then
			throw std.fs.FileSystemError( std.fs.FileSystemErrorKind.unsupported_operation, std.fs.FileSystemOperation.open, shown, 0 as UInt64, std.fs.ErrorDomain.errno, "Cannot open " + shown + ": not following a link is not supported here" )
		endif
		var native = name.__Native( )
		var fd = __OpenFile( native, flags )
		if fd < 0 as Int32 then
			__FileFailed( std.fs.FileSystemOperation.open, shown )
		endif
		var result as std.io.File
		result.__Adopt( fd, options.append )
		result.__SetPath( shown )
		return result
	endfunction
endnamespace

' std.io's file functions for a std.fs.Path.  The bytes of the path are used as
' they are
namespace std.io
	function open_read( readonly path as std.fs.Path ) as std.io.File
		var options as std.fs.OpenOptions
		return std.fs.open( path, options )
	endfunction

	function open_write( readonly path as std.fs.Path ) as std.io.File
		var options as std.fs.OpenOptions
		options.access = std.fs.FileAccess.write
		options.disposition = std.fs.FileDisposition.create_or_truncate
		return std.fs.open( path, options )
	endfunction

	function open_append( readonly path as std.fs.Path ) as std.io.File
		var options as std.fs.OpenOptions
		options.access = std.fs.FileAccess.write
		options.disposition = std.fs.FileDisposition.open_or_create
		options.append = true
		return std.fs.open( path, options )
	endfunction

	function read_text( readonly path as std.fs.Path ) as String
		var f = std.io.open_read( path )
		return f.read_text( )
	endfunction

	function read_bytes( readonly path as std.fs.Path ) as Byte[]
		var f = std.io.open_read( path )
		return f.read_bytes( )
	endfunction

	function write_text( readonly path as std.fs.Path, readonly text as String )
		var f = std.io.open_write( path )
		f.write( text )
		f.close( )
	endfunction

	function write_bytes( readonly path as std.fs.Path, readonly bytes as Byte[] )
		var f = std.io.open_write( path )
		f.write_bytes( bytes )
		f.close( )
	endfunction

	function append_text( readonly path as std.fs.Path, readonly text as String )
		var f = std.io.open_append( path )
		f.write( text )
		f.close( )
	endfunction

	' true when the file exists and can be read
	unsafe function file_exists( readonly path as std.fs.Path ) as Boolean
		var native = path.__Native( )
		return std.io.file_exists( native )
	endfunction

	unsafe function delete_file( readonly path as std.fs.Path )
		var native = path.__Native( )
		std.io.delete_file( native )
	endfunction
endnamespace

' PROVIDES: std.fs.create_directory std.fs.remove_file std.fs.remove_file_if_exists std.fs.remove_directory std.fs.remove_directory_if_exists std.fs.rename std.fs.replace std.fs.current_directory
' ----------------------------------------------------------------------------
' Making, removing and renaming
' ----------------------------------------------------------------------------
' Each is one call of the system, which does all or nothing.  None asks first
' whether it can.  Linux only.  A path is a std.fs.Path, a String, a
' std.CString or a std.CStringView

namespace std.fs.private
	declare function make_directory lib "c" alias "mkdir" ( path as std.CStringView, mode as Int32 ) as Int32
	declare function unlink_entry lib "c" alias "unlink" ( path as std.CStringView ) as Int32
	declare function remove_empty lib "c" alias "rmdir" ( path as std.CStringView ) as Int32
	declare function rename_over lib "c" alias "rename" ( source as std.CStringView, destination as std.CStringView ) as Int32
	declare function rename_with lib "c" alias "renameat2" ( source_directory as Int32, source as std.CStringView, destination_directory as Int32, destination as std.CStringView, flags as UInt32 ) as Int32
	declare function working_directory lib "c" alias "getcwd" ( units as Byte[] mutable, size as UInt64 ) as Handle

	unsafe function unsupported( operation as std.fs.FileSystemOperation, readonly shown as String )
		throw std.fs.FileSystemError( std.fs.FileSystemErrorKind.unsupported_operation, operation, shown, 0 as UInt64, std.fs.ErrorDomain.errno, std.fs.__FailedText( operation ) + shown + ": not supported here yet" )
	endfunction

	unsafe function make( readonly path as std.fs.Path )
		when std.target.os = "linux" then
			var native = path.__Native( )
			' Everyone's, less what the umask takes away
			if std.fs.private.make_directory( native, 511 as Int32 ) <> 0 as Int32 then
				__FileFailed( std.fs.FileSystemOperation.create, path.to_display_string( ) )
			endif
		else
			std.fs.private.unsupported( std.fs.FileSystemOperation.create, path.to_display_string( ) )
		endwhen
	endfunction

	' Gives false when there is nothing of that name and absent_is_good
	unsafe function remove( readonly path as std.fs.Path, directory as Boolean, absent_is_good as Boolean ) as Boolean
		when std.target.os = "linux" then
			var native = path.__Native( )
			var result = 0 as Int32
			if directory then
				result = std.fs.private.remove_empty( native )
			else
				result = std.fs.private.unlink_entry( native )
			endif
			if result = 0 as Int32 then
				return true
			endif
			var code = __Errno( )
			' ENOENT
			if code = 2 as Int32 and absent_is_good then
				return false
			endif
			' Some file systems say EEXIST of a directory that is not empty
			if directory and code = 17 as Int32 then
				code = 39 as Int32
			endif
			__FileFailedCode( std.fs.FileSystemOperation.remove, path.to_display_string( ), code )
			return false
		else
			std.fs.private.unsupported( std.fs.FileSystemOperation.remove, path.to_display_string( ) )
			return false
		endwhen
	endfunction

	' Whether the bytes of inner are those of outer, a /, and more
	function is_under( readonly inner as std.fs.Path, readonly outer as std.fs.Path ) as Boolean
		var long = inner.__Native( )
		var short = outer.__Native( )
		if long.size( ) <= short.size( ) or long[short.size( )] as UInt8 <> 47 as UInt8 then
			return false
		endif
		for n = 0 to short.size( )
			if long[n] as UInt8 <> short[n] as UInt8 then
				return false
			endif
		next
		return true
	endfunction

	unsafe function move_name( readonly source as std.fs.Path, readonly destination as std.fs.Path, over as Boolean )
		var operation = std.fs.FileSystemOperation.rename
		if over then
			operation = std.fs.FileSystemOperation.replace
		endif
		when std.target.os = "linux" then
			var from = source.__Native( )
			var into = destination.__Native( )
			var result = 0 as Int32
			if over then
				result = std.fs.private.rename_over( from, into )
			else
				' AT_FDCWD is -100, and RENAME_NOREPLACE is 1
				result = std.fs.private.rename_with( -100 as Int32, from, -100 as Int32, into, 1 as UInt32 )
			endif
			if result = 0 as Int32 then
				return
			endif
			var code = __Errno( )
			var reason = __TextAt( __StrError( code ) )
			var text = "Cannot rename " + source.to_display_string( ) + " to " + destination.to_display_string( ) + ": " + reason
			if over then
				text = "Cannot replace " + destination.to_display_string( ) + " with " + source.to_display_string( ) + ": " + reason
			endif
			var kind = std.fs.__ErrnoKind( code )
			' Without RENAME_NOREPLACE: ENOSYS from the kernel, and EINVAL from
			' the file system.  EINVAL is also a directory moved into itself
			if not over and ( code = 38 as Int32 or ( code = 22 as Int32 and not std.fs.private.is_under( destination, source ) ) ) then
				kind = std.fs.FileSystemErrorKind.unsupported_operation
			endif
			var error = std.fs.FileSystemError( kind, operation, source.to_display_string( ), code as UInt64, std.fs.ErrorDomain.errno, text )
			error.destination = destination.to_display_string( )
			throw error
		else
			std.fs.private.unsupported( operation, source.to_display_string( ) )
		endwhen
	endfunction

	unsafe function read_current( ) as std.fs.Path
		when std.target.os = "linux" then
			var size = 256
			loop
				var units as Byte[]
				units.resize( size )
				if not std.is_null( std.fs.private.working_directory( units, size as UInt64 ) ) then
					var length = 0
					while units[length] as UInt8 <> 0 as UInt8
						length = length + 1
					wend
					units.resize( length )
					return std.fs.Path( std.CString( units ) )
				endif
				var code = __Errno( )
				' ERANGE
				if code <> 34 as Int32 then
					__FileFailedCode( std.fs.FileSystemOperation.current_directory, "", code )
				endif
				size = size * 2
			endloop
		else
			std.fs.private.unsupported( std.fs.FileSystemOperation.current_directory, "" )
			return std.fs.Path( )
		endwhen
	endfunction
endnamespace

namespace std.fs
	' Makes one directory, in one that is there.  Fails when the name is taken
	function create_directory( readonly path ) where std.fs.private.is_path_like( std.refl.typeof( path ) )
		std.fs.private.make( std.fs.Path( path ) )
	endfunction

	' Removes a file, or a symbolic link and not what it names.  Not a directory
	function remove_file( readonly path ) where std.fs.private.is_path_like( std.refl.typeof( path ) )
		_ = std.fs.private.remove( std.fs.Path( path ), false, false )
	endfunction

	' The same, giving false when there is nothing of that name
	function remove_file_if_exists( readonly path ) as Boolean where std.fs.private.is_path_like( std.refl.typeof( path ) )
		return std.fs.private.remove( std.fs.Path( path ), false, true )
	endfunction

	' Removes a directory that has nothing in it
	function remove_directory( readonly path ) where std.fs.private.is_path_like( std.refl.typeof( path ) )
		_ = std.fs.private.remove( std.fs.Path( path ), true, false )
	endfunction

	function remove_directory_if_exists( readonly path ) as Boolean where std.fs.private.is_path_like( std.refl.typeof( path ) )
		return std.fs.private.remove( std.fs.Path( path ), true, true )
	endfunction

	' Gives a file or a directory another name, which must not be taken.  Both
	' are on one file system.  Where the system cannot promise not to write over
	' what is there, it throws unsupported_operation
	function rename( readonly source, readonly destination ) where std.fs.private.is_path_like( std.refl.typeof( source ) ) and std.fs.private.is_path_like( std.refl.typeof( destination ) )
		std.fs.private.move_name( std.fs.Path( source ), std.fs.Path( destination ), false )
	endfunction

	' The same, writing over what has the name: a file with a file, and a
	' directory that is empty with a directory.  Others see the old or the new
	function replace( readonly source, readonly destination ) where std.fs.private.is_path_like( std.refl.typeof( source ) ) and std.fs.private.is_path_like( std.refl.typeof( destination ) )
		std.fs.private.move_name( std.fs.Path( source ), std.fs.Path( destination ), true )
	endfunction

	' The directory that paths without a root are from
	function current_directory( ) as std.fs.Path
		return std.fs.private.read_current( )
	endfunction
endnamespace

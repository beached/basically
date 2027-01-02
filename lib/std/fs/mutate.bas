' PROVIDES: std.fs.create_directory std.fs.remove_file std.fs.remove_file_if_exists std.fs.remove_directory std.fs.remove_directory_if_exists std.fs.rename std.fs.replace std.fs.current_directory std.fs.create_directory_if_missing std.fs.create_directories std.fs.set_current_directory std.fs.absolute std.fs.resolve_existing std.fs.create_symbolic_link std.fs.create_hard_link std.fs.read_link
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

namespace std.fs.private
	declare function change_directory lib "c" alias "chdir" ( path as std.CStringView ) as Int32
	declare function make_symbolic_link lib "c" alias "symlink" ( target as std.CStringView, name as std.CStringView ) as Int32
	declare function make_hard_link lib "c" alias "link" ( existing as std.CStringView, name as std.CStringView ) as Int32
	declare function link_target lib "c" alias "readlink" ( path as std.CStringView, units as Byte[] mutable, size as UInt64 ) as Int64
	declare function real_path lib "c" alias "realpath" ( path as std.CStringView, resolved as Handle ) as Handle

	' Makes a directory, and gives false when there is one already
	unsafe function make_if_missing( readonly path as std.fs.Path ) as Boolean
		try
			std.fs.private.make( path )
		catch( e as std.fs.FileSystemError )
			if e.kind = std.fs.FileSystemErrorKind.already_exists and std.fs.is_directory( path ) then
				return false
			endif
			throw e
		endtry
		return true
	endfunction

	' Makes the directories above path that are not there, and path
	unsafe function make_all( readonly path as std.fs.Path )
		try
			_ = std.fs.private.make_if_missing( path )
			return
		catch( e as std.fs.FileSystemError )
			if e.kind <> std.fs.FileSystemErrorKind.not_found then
				throw e
			endif
			var above = path.parent( )
			var none = std.fs.Path( )
			if above = none or above = path then
				throw e
			endif
			std.fs.private.make_all( above )
		endtry
		_ = std.fs.private.make_if_missing( path )
	endfunction

	unsafe function fail_pair( operation as std.fs.FileSystemOperation, readonly source as String, readonly destination as String, code as Int32, readonly text as String )
		var error = std.fs.FileSystemError( std.fs.__ErrnoKind( code ), operation, source, code as UInt64, std.fs.ErrorDomain.errno, text + ": " + __TextAt( __StrError( code ) ) )
		error.destination = destination
		throw error
	endfunction

	' A link named name: a symbolic one to target, or a hard one of it
	unsafe function make_link( readonly target as std.fs.Path, readonly name as std.fs.Path, symbolic as Boolean )
		when std.target.os = "linux" then
			var points_at = target.__Native( )
			var made = name.__Native( )
			var result = 0 as Int32
			if symbolic then
				result = std.fs.private.make_symbolic_link( points_at, made )
			else
				result = std.fs.private.make_hard_link( points_at, made )
			endif
			if result <> 0 as Int32 then
				var code = __Errno( )
				std.fs.private.fail_pair( std.fs.FileSystemOperation.link, target.to_display_string( ), name.to_display_string( ), code, "Cannot make the link " + name.to_display_string( ) + " to " + target.to_display_string( ) )
			endif
		else
			std.fs.private.unsupported( std.fs.FileSystemOperation.link, name.to_display_string( ) )
		endwhen
	endfunction

	unsafe function read_target( readonly path as std.fs.Path ) as std.fs.Path
		when std.target.os = "linux" then
			var native = path.__Native( )
			var size = 256
			loop
				var units as Byte[]
				units.resize( size )
				var count = std.fs.private.link_target( native, units, size as UInt64 )
				if count < 0 then
					__FileFailed( std.fs.FileSystemOperation.read_link, path.to_display_string( ) )
				endif
				' A full buffer can have cut it short
				if count < size then
					units.resize( count )
					return std.fs.Path( std.CString( units ) )
				endif
				size = size * 2
			endloop
		else
			std.fs.private.unsupported( std.fs.FileSystemOperation.read_link, path.to_display_string( ) )
			return std.fs.Path( )
		endwhen
	endfunction

	unsafe function resolve( readonly path as std.fs.Path ) as std.fs.Path
		when std.target.os = "linux" then
			var native = path.__Native( )
			var none as Handle
			var found = std.fs.private.real_path( native, none )
			if std.is_null( found ) then
				__FileFailed( std.fs.FileSystemOperation.resolve, path.to_display_string( ) )
			endif
			var units as Byte[]
			std.copy_from_handle( found, std.platform.linux.strlen( found ) as Int64, units )
			std.platform.posix.free( found )
			return std.fs.Path( std.CString( units ) )
		else
			std.fs.private.unsupported( std.fs.FileSystemOperation.resolve, path.to_display_string( ) )
			return std.fs.Path( )
		endwhen
	endfunction

	unsafe function enter( readonly path as std.fs.Path )
		when std.target.os = "linux" then
			var native = path.__Native( )
			if std.fs.private.change_directory( native ) <> 0 as Int32 then
				__FileFailed( std.fs.FileSystemOperation.set_current_directory, path.to_display_string( ) )
			endif
		else
			std.fs.private.unsupported( std.fs.FileSystemOperation.set_current_directory, path.to_display_string( ) )
		endwhen
	endfunction
endnamespace

namespace std.fs
	' Makes a directory unless there is one, and gives whether it made it.  What
	' has the name and is not a directory, or a link to one, throws
	function create_directory_if_missing( readonly path ) as Boolean where std.fs.private.is_path_like( std.refl.typeof( path ) )
		return std.fs.private.make_if_missing( std.fs.Path( path ) )
	endfunction

	' Makes the directory and those above it that are not there
	function create_directories( readonly path ) where std.fs.private.is_path_like( std.refl.typeof( path ) )
		std.fs.private.make_all( std.fs.Path( path ) )
	endfunction

	' Of the whole process, so every task sees it
	function set_current_directory( readonly path ) where std.fs.private.is_path_like( std.refl.typeof( path ) )
		std.fs.private.enter( std.fs.Path( path ) )
	endfunction

	' The path with a root: path itself, or from the current directory.  Nothing
	' is looked up, and . and .. stay.  The empty path throws
	function absolute( readonly path ) as std.fs.Path where std.fs.private.is_path_like( std.refl.typeof( path ) )
		var given = std.fs.Path( path )
		if given = std.fs.Path( ) then
			std.fs.private.fail( "", "it is empty" )
		endif
		if given.is_absolute( ) then
			return given
		endif
		return std.fs.current_directory( ).join( given )
	endfunction

	' The path of what path names, with a root and without links, . or ..  All
	' of it has to be there
	function resolve_existing( readonly path ) as std.fs.Path where std.fs.private.is_path_like( std.refl.typeof( path ) )
		return std.fs.private.resolve( std.fs.Path( path ) )
	endfunction

	' A link named link whose text is target, which need not name anything
	function create_symbolic_link( readonly target, readonly link ) where std.fs.private.is_path_like( std.refl.typeof( target ) ) and std.fs.private.is_path_like( std.refl.typeof( link ) )
		std.fs.private.make_link( std.fs.Path( target ), std.fs.Path( link ), true )
	endfunction

	' Another name for the file existing, on the same file system
	function create_hard_link( readonly existing, readonly link ) where std.fs.private.is_path_like( std.refl.typeof( existing ) ) and std.fs.private.is_path_like( std.refl.typeof( link ) )
		std.fs.private.make_link( std.fs.Path( existing ), std.fs.Path( link ), false )
	endfunction

	' What a symbolic link says, as it is: a relative one is from the directory
	' the link is in
	function read_link( readonly path ) as std.fs.Path where std.fs.private.is_path_like( std.refl.typeof( path ) )
		return std.fs.private.read_target( std.fs.Path( path ) )
	endfunction
endnamespace

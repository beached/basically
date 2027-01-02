' PROVIDES: std.fs.get_info std.fs.try_get_info std.fs.exists std.fs.is_file std.fs.is_directory std.fs.is_symbolic_link std.fs.same_file std.fs.FileInfo std.fs.FileIdentity std.fs.FilePermissions std.fs.FileType
' ----------------------------------------------------------------------------
' What a file is
' ----------------------------------------------------------------------------
' A FileInfo is what the system said at one time.  Nothing is asked again when
' its members are read, and the file can have changed since.  Linux only, with
' statx

import std.time

namespace std.fs.private
	' C's struct statx, which is the same for every processor
	class Statx layout c
		var mask as UInt32
		var block_size as UInt32
		var attributes as UInt64
		var links as UInt32
		var user as UInt32
		var group as UInt32
		var mode as UInt16
		var spare as UInt16
		var inode as UInt64
		var size as UInt64
		var blocks as UInt64
		var attributes_mask as UInt64
		var accessed_seconds as Int64
		var accessed_nanoseconds as UInt32
		var accessed_spare as Int32
		var created_seconds as Int64
		var created_nanoseconds as UInt32
		var created_spare as Int32
		var changed_seconds as Int64
		var changed_nanoseconds as UInt32
		var changed_spare as Int32
		var modified_seconds as Int64
		var modified_nanoseconds as UInt32
		var modified_spare as Int32
		var special_major as UInt32
		var special_minor as UInt32
		var device_major as UInt32
		var device_minor as UInt32
		var rest as UInt64[const 14]
	endclass

	declare function statx lib "c" ( directory as Int32, path as std.CStringView, flags as Int32, mask as UInt32, result as std.fs.private.Statx mutable ) as Int32

	' Gives 0, or the errno of what failed.  A descriptor of -100 is the current
	' directory, and an empty path is the descriptor itself
	unsafe function read_statx( fd as Int32, readonly path as std.CString, follow as Boolean, result as std.fs.private.Statx mutable ) as Int32
		when std.target.os = "linux" then
			var flags = 0 as Int32
			if not follow then
				' AT_SYMLINK_NOFOLLOW
				flags = 256 as Int32
			endif
			if path.size( ) = 0 then
				' AT_EMPTY_PATH
				flags = flags | 4096 as Int32
			endif
			' STATX_BASIC_STATS and STATX_BTIME
			if std.fs.private.statx( fd, path, flags, 4095 as UInt32, result ) <> 0 as Int32 then
				return __Errno( )
			endif
			return 0 as Int32
		else
			' ENOSYS
			return 38 as Int32
		endwhen
	endfunction

	' A time, unless it is not there or is too far from 1970 to count in
	' nanoseconds
	function time_of( there as Boolean, seconds as Int64, nanoseconds as UInt32 ) as std.Optional( of std.time.TimePoint )
		if not there or seconds > 9223372035 or seconds < -9223372035 then
			return std.Optional( of std.time.TimePoint )( )
		endif
		var since = std.time.Duration( seconds * 1000000000 + nanoseconds as Int64 )
		return std.Optional( of std.time.TimePoint )( std.time.TimePoint( since ) )
	endfunction
endnamespace

namespace std.fs
	enum FileType
		regular_file
		directory
		symbolic_link
		block_device
		character_device
		socket
		pipe
		other
	endenum

	' Which file it is, whatever it is named.  It can be given to another file
	' once this one is gone
	class FileIdentity
		private var device as UInt64
		private var inode as UInt64

		function FileIdentity( )
		endfunction

		function FileIdentity( device_number as UInt64, inode_number as UInt64 )
			device = device_number
			inode = inode_number
		endfunction

		function __Same( readonly other as std.fs.FileIdentity ) as Boolean
			return device = other.device and inode = other.inode
		endfunction
	endclass

	' The permission bits of POSIX, such as 420 for rw-r--r--
	class FilePermissions
		var mode as Int32
	endclass

	' A member is empty when the system did not give it
	class FileInfo
		var type = std.fs.FileType.other
		' Of a regular file or a symbolic link
		var size as std.Optional( of Int64 )
		var identity as std.Optional( of std.fs.FileIdentity )
		var created as std.Optional( of std.time.TimePoint )
		var modified as std.Optional( of std.time.TimePoint )
		var accessed as std.Optional( of std.time.TimePoint )
		' When what is known about the file last changed, which POSIX has
		var status_changed as std.Optional( of std.time.TimePoint )
		var hard_link_count as std.Optional( of Int64 )
		var permissions as std.Optional( of std.fs.FilePermissions )
	endclass
endnamespace

operator =( left as std.fs.FileIdentity, right as std.fs.FileIdentity ) as Boolean
	return left.__Same( right )
endoperator

operator <>( left as std.fs.FileIdentity, right as std.fs.FileIdentity ) as Boolean
	return not left.__Same( right )
endoperator

namespace std.fs.private
	function type_of_kind( kind as Int32 ) as std.fs.FileType
		if kind = 8 as Int32 then
			return std.fs.FileType.regular_file
		elseif kind = 4 as Int32 then
			return std.fs.FileType.directory
		elseif kind = 10 as Int32 then
			return std.fs.FileType.symbolic_link
		elseif kind = 6 as Int32 then
			return std.fs.FileType.block_device
		elseif kind = 2 as Int32 then
			return std.fs.FileType.character_device
		elseif kind = 12 as Int32 then
			return std.fs.FileType.socket
		elseif kind = 1 as Int32 then
			return std.fs.FileType.pipe
		endif
		return std.fs.FileType.other
	endfunction

	function info_of( readonly raw as std.fs.private.Statx ) as std.fs.FileInfo
		var info as std.fs.FileInfo
		var mask = raw.mask
		var mode = raw.mode as Int32
		' The kind is in the top 4 of the 16 bits
		info.type = std.fs.private.type_of_kind( mode >> 12 )
		var sized = info.type = std.fs.FileType.regular_file or info.type = std.fs.FileType.symbolic_link
		if sized and ( mask & 512 as UInt32 ) <> 0 as UInt32 then
			info.size = std.Optional( of Int64 )( raw.size as Int64 )
		endif
		if ( mask & 256 as UInt32 ) <> 0 as UInt32 then
			var device = ( raw.device_major as UInt64 << 32 ) | raw.device_minor as UInt64
			info.identity = std.Optional( of std.fs.FileIdentity )( std.fs.FileIdentity( device, raw.inode ) )
		endif
		if ( mask & 4 as UInt32 ) <> 0 as UInt32 then
			info.hard_link_count = std.Optional( of Int64 )( raw.links as Int64 )
		endif
		if ( mask & 2 as UInt32 ) <> 0 as UInt32 then
			var permissions as std.fs.FilePermissions
			permissions.mode = mode & 4095 as Int32
			info.permissions = std.Optional( of std.fs.FilePermissions )( permissions )
		endif
		info.accessed = std.fs.private.time_of( ( mask & 32 as UInt32 ) <> 0 as UInt32, raw.accessed_seconds, raw.accessed_nanoseconds )
		info.modified = std.fs.private.time_of( ( mask & 64 as UInt32 ) <> 0 as UInt32, raw.modified_seconds, raw.modified_nanoseconds )
		info.status_changed = std.fs.private.time_of( ( mask & 128 as UInt32 ) <> 0 as UInt32, raw.changed_seconds, raw.changed_nanoseconds )
		info.created = std.fs.private.time_of( ( mask & 2048 as UInt32 ) <> 0 as UInt32, raw.created_seconds, raw.created_nanoseconds )
		return info
	endfunction

	unsafe function fail_info( code as Int32, readonly shown as String )
		when std.target.os = "linux" then
			__FileFailedCode( std.fs.FileSystemOperation.get_info, shown, code )
		else
			throw std.fs.FileSystemError( std.fs.FileSystemErrorKind.unsupported_operation, std.fs.FileSystemOperation.get_info, shown, 0 as UInt64, std.fs.ErrorDomain.errno, "Cannot get information about " + shown + ": not supported here yet" )
		endwhen
	endfunction

	unsafe function info_at( readonly path as std.fs.Path, follow as Boolean ) as std.Optional( of std.fs.FileInfo )
		var raw as std.fs.private.Statx
		var native = path.__Native( )
		var code = 2 as Int32
		' The empty path is not a name of anything, and statx would take it to
		' be the current directory
		if native.size( ) <> 0 then
			code = std.fs.private.read_statx( -100 as Int32, native, follow, raw )
		endif
		' ENOENT
		if code = 2 as Int32 then
			return std.Optional( of std.fs.FileInfo )( )
		endif
		if code <> 0 as Int32 then
			std.fs.private.fail_info( code, path.to_display_string( ) )
		endif
		return std.Optional( of std.fs.FileInfo )( std.fs.private.info_of( raw ) )
	endfunction
endnamespace

' A path is a std.fs.Path, a String, a std.CString or a std.CStringView.  A
' symbolic link is followed to what it names, unless links is no_follow
namespace std.fs
	' Empty when there is nothing of that name
	function try_get_info( readonly path, links as std.fs.LinkPolicy = std.fs.LinkPolicy.follow ) as std.Optional( of std.fs.FileInfo ) where std.fs.private.is_path_like( std.refl.typeof( path ) )
		return std.fs.private.info_at( std.fs.Path( path ), links = std.fs.LinkPolicy.follow )
	endfunction

	function get_info( readonly path, links as std.fs.LinkPolicy = std.fs.LinkPolicy.follow ) as std.fs.FileInfo where std.fs.private.is_path_like( std.refl.typeof( path ) )
		var name = std.fs.Path( path )
		var found = std.fs.private.info_at( name, links = std.fs.LinkPolicy.follow )
		if not found.has_value( ) then
			std.fs.private.fail_info( 2 as Int32, name.to_display_string( ) )
		endif
		return found.value( )
	endfunction

	' Of the file that is open, whatever has its name now.  What is written and
	' not yet given to the system is not counted; file.size( ) does count it
	function get_info( readonly file as std.io.File ) as std.fs.FileInfo
		var raw as std.fs.private.Statx
		var code = std.fs.private.read_statx( file.__Descriptor( ), std.CString( "" ), true, raw )
		if code <> 0 as Int32 then
			std.fs.private.fail_info( code, file.__Path( ) )
		endif
		return std.fs.private.info_of( raw )
	endfunction

	' false when there is nothing of that name, which includes a link to nothing.
	' What cannot be asked about, such as for lack of permission, throws
	function exists( readonly path ) as Boolean where std.fs.private.is_path_like( std.refl.typeof( path ) )
		return std.fs.try_get_info( path ).has_value( )
	endfunction

	function is_file( readonly path ) as Boolean where std.fs.private.is_path_like( std.refl.typeof( path ) )
		var found = std.fs.try_get_info( path )
		return found.has_value( ) and found.value( ).type = std.fs.FileType.regular_file
	endfunction

	function is_directory( readonly path ) as Boolean where std.fs.private.is_path_like( std.refl.typeof( path ) )
		var found = std.fs.try_get_info( path )
		return found.has_value( ) and found.value( ).type = std.fs.FileType.directory
	endfunction

	function is_symbolic_link( readonly path ) as Boolean where std.fs.private.is_path_like( std.refl.typeof( path ) )
		var found = std.fs.try_get_info( path, std.fs.LinkPolicy.no_follow )
		return found.has_value( ) and found.value( ).type = std.fs.FileType.symbolic_link
	endfunction

	' true when both name one file.  Both have to be there
	function same_file( readonly first, readonly second ) as Boolean where std.fs.private.is_path_like( std.refl.typeof( first ) ) and std.fs.private.is_path_like( std.refl.typeof( second ) )
		var a = std.fs.get_info( first ).identity
		var b = std.fs.get_info( second ).identity
		return a.has_value( ) and b.has_value( ) and a.value( ) = b.value( )
	endfunction
endnamespace

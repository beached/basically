' PROVIDES: std.fs.application_path std.fs.application_directory std.fs.application_name std.fs.get_space_info std.fs.SpaceInfo std.fs.home_directory std.fs.temp_directory_path std.fs.user_config_directory std.fs.user_data_directory std.fs.user_cache_directory std.fs.user_state_directory
' ----------------------------------------------------------------------------
' Where things are, and the room there is
' ----------------------------------------------------------------------------
' The standard places follow the XDG base directory rules.  None is made.
' Linux only

namespace std.fs
	' Of a file system, in bytes
	class SpaceInfo
		var capacity = 0
		' Not used, counting what is kept for the system's own user
		var free = 0
		' What this program's user can use
		var available = 0
	endclass
endnamespace

namespace std.fs.private
	' The start of C's struct statvfs, and room for the rest of it
	class Space64 layout c
		var block_size as UInt64
		var fragment_size as UInt64
		var blocks as UInt64
		var free_blocks as UInt64
		var available_blocks as UInt64
		var rest as UInt64[const 20]
	endclass

	' The same of statvfs64 where a long is 32 bits
	class Space32 layout c
		var block_size as UInt32
		var fragment_size as UInt32
		var blocks as UInt64
		var free_blocks as UInt64
		var available_blocks as UInt64
		var rest as UInt64[const 20]
	endclass

	' C's struct passwd
	class Account layout c
		private var name as Handle
		private var password as Handle
		private var user as UInt32
		private var group as UInt32
		private var description as Handle
		private var home as Handle
		private var shell as Handle

		unsafe function home_directory( ) as Handle
			return home
		endfunction
	endclass

	declare function space64 lib "c" alias "statvfs" ( path as std.CStringView, result as std.fs.private.Space64 mutable ) as Int32
	declare function space32 lib "c" alias "statvfs64" ( path as std.CStringView, result as std.fs.private.Space32 mutable ) as Int32
	declare function user_account lib "c" alias "getpwuid_r" ( user as UInt32, account as std.fs.private.Account mutable, units as Byte[] mutable, size as UInt64, found as Handle mutable ) as Int32
	declare function real_user lib "c" alias "getuid" ( ) as UInt32
	declare function variable lib "c" alias "getenv" ( name as std.CStringView ) as Handle

	unsafe function not_supported( operation as std.fs.FileSystemOperation, readonly what as String )
		throw std.fs.FileSystemError( std.fs.FileSystemErrorKind.unsupported_operation, operation, what, 0 as UInt64, std.fs.ErrorDomain.errno, std.fs.__FailedText( operation ) + what + ": not supported here yet" )
	endfunction

	' The bytes of a C string
	unsafe function path_at( text as Handle ) as std.fs.Path
		var units as Byte[]
		std.copy_from_handle( text, std.platform.linux.strlen( text ) as Int64, units )
		return std.fs.Path( std.CString( units ) )
	endfunction

	' The path an environment variable holds, and empty when it is not set or
	' is not a path with a root, which the XDG rules say to ignore
	unsafe function from_environment( readonly name as std.CStringView ) as std.fs.Path
		var text = std.fs.private.variable( name )
		if std.is_null( text ) then
			return std.fs.Path( )
		endif
		var path = std.fs.private.path_at( text )
		if not path.is_absolute( ) then
			return std.fs.Path( )
		endif
		return path
	endfunction

	' HOME, or what the system says of the user
	unsafe function home( ) as std.fs.Path
		when std.target.os = "linux" then
			var set_to = std.fs.private.from_environment( "HOME" )
			if set_to <> std.fs.Path( ) then
				return set_to
			endif
			var size = 1024
			loop
				var account as std.fs.private.Account
				var units as Byte[]
				units.resize( size )
				var found as Handle
				var code = std.fs.private.user_account( std.fs.private.real_user( ), account, units, size as UInt64, found )
				' ERANGE
				if code = 34 as Int32 then
					size = size * 2
					continue
				endif
				if code <> 0 as Int32 then
					__FileFailedCode( std.fs.FileSystemOperation.find, "the home directory", code )
				endif
				if std.is_null( found ) then
					' ENOENT
					__FileFailedCode( std.fs.FileSystemOperation.find, "the home directory", 2 as Int32 )
				endif
				return std.fs.private.path_at( account.home_directory( ) )
			endloop
		else
			std.fs.private.not_supported( std.fs.FileSystemOperation.find, "the home directory" )
			return std.fs.Path( )
		endwhen
	endfunction

	' The directory a variable names, or else under the home directory
	unsafe function user_place( readonly name as std.CStringView, readonly under_home as String ) as std.fs.Path
		when std.target.os = "linux" then
			var set_to = std.fs.private.from_environment( name )
			if set_to <> std.fs.Path( ) then
				return set_to
			endif
			return std.fs.private.home( ).join( under_home )
		else
			std.fs.private.not_supported( std.fs.FileSystemOperation.find, "the user's directory" )
			return std.fs.Path( )
		endwhen
	endfunction

	unsafe function temporary( ) as std.fs.Path
		when std.target.os = "linux" then
			var set_to = std.fs.private.from_environment( "TMPDIR" )
			if set_to <> std.fs.Path( ) then
				return set_to
			endif
			return std.fs.Path( "/tmp" )
		else
			std.fs.private.not_supported( std.fs.FileSystemOperation.find, "the directory for temporary files" )
			return std.fs.Path( )
		endwhen
	endfunction

	unsafe function program( ) as std.fs.Path
		when std.target.os = "linux" then
			try
				return std.fs.read_link( "/proc/self/exe" )
			catch( e as std.fs.FileSystemError )
				__FileFailedCode( std.fs.FileSystemOperation.find, "this program", e.native_code as Int32 )
			endtry
			return std.fs.Path( )
		else
			std.fs.private.not_supported( std.fs.FileSystemOperation.find, "this program" )
			return std.fs.Path( )
		endwhen
	endfunction

	function space_of( fragment as UInt64, block as UInt64, blocks as UInt64, free as UInt64, available as UInt64 ) as std.fs.SpaceInfo
		var size = fragment
		if size = 0 as UInt64 then
			size = block
		endif
		var result as std.fs.SpaceInfo
		result.capacity = ( blocks * size ) as Int64
		result.free = ( free * size ) as Int64
		result.available = ( available * size ) as Int64
		return result
	endfunction

	unsafe function space( readonly path as std.fs.Path ) as std.fs.SpaceInfo
		when std.target.os = "linux" then
			var native = path.__Native( )
			when std.target.arch = "arm" or std.target.arch = "armeb" or std.target.arch = "thumb" or std.target.arch = "thumbeb" or std.target.arch = "i386" or std.target.arch = "mips" or std.target.arch = "mipsel" or std.target.arch = "powerpc" or std.target.arch = "powerpcle" or std.target.arch = "sparc" then
				var raw as std.fs.private.Space32
				if std.fs.private.space32( native, raw ) <> 0 as Int32 then
					__FileFailed( std.fs.FileSystemOperation.get_space, path.to_display_string( ) )
				endif
				return std.fs.private.space_of( raw.fragment_size as UInt64, raw.block_size as UInt64, raw.blocks, raw.free_blocks, raw.available_blocks )
			else
				var raw as std.fs.private.Space64
				if std.fs.private.space64( native, raw ) <> 0 as Int32 then
					__FileFailed( std.fs.FileSystemOperation.get_space, path.to_display_string( ) )
				endif
				return std.fs.private.space_of( raw.fragment_size, raw.block_size, raw.blocks, raw.free_blocks, raw.available_blocks )
			endwhen
		else
			std.fs.private.not_supported( std.fs.FileSystemOperation.get_space, path.to_display_string( ) )
			return std.fs.SpaceInfo( )
		endwhen
	endfunction
endnamespace

namespace std.fs
	' The file of the program that is running, as the system names it.  One that
	' was removed since can have " (deleted)" after its name
	function application_path( ) as std.fs.Path
		return std.fs.private.program( )
	endfunction

	function application_directory( ) as std.fs.Path
		return std.fs.application_path( ).parent( )
	endfunction

	function application_name( ) as std.fs.PathName
		return std.fs.PathName( std.fs.application_path( ).filename( ) )
	endfunction

	' Of the file system that path is on
	function get_space_info( readonly path ) as std.fs.SpaceInfo where std.fs.private.is_path_like( std.refl.typeof( path ) )
		return std.fs.private.space( std.fs.Path( path ) )
	endfunction

	function home_directory( ) as std.fs.Path
		return std.fs.private.home( )
	endfunction

	' TMPDIR, or /tmp
	function temp_directory_path( ) as std.fs.Path
		return std.fs.private.temporary( )
	endfunction

	' Where programs keep what their user sets, what they make for the user,
	' what can be made again, and what is kept between runs
	function user_config_directory( ) as std.fs.Path
		return std.fs.private.user_place( "XDG_CONFIG_HOME", ".config" )
	endfunction

	function user_data_directory( ) as std.fs.Path
		return std.fs.private.user_place( "XDG_DATA_HOME", ".local/share" )
	endfunction

	function user_cache_directory( ) as std.fs.Path
		return std.fs.private.user_place( "XDG_CACHE_HOME", ".cache" )
	endfunction

	function user_state_directory( ) as std.fs.Path
		return std.fs.private.user_place( "XDG_STATE_HOME", ".local/state" )
	endfunction
endnamespace

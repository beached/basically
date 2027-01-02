' ----------------------------------------------------------------------------
' Platform
' ----------------------------------------------------------------------------
' What differs between operating systems, for the standard library's own use.
' The types built on it hold no flags, error codes or struct layouts.  A
' DECLARE that nothing uses is not linked, so those of other systems do no harm.
' Where two systems do the same job, the functions have the same names and
' parameters

namespace std.platform.posix

	' struct timespec, where its fields are 64-bit
	class Timespec layout c
		var sec = 0
		var nsec = 0
	endclass

	declare function clock_gettime lib "c" ( clock_id as Int32, ts as Timespec mutable ) as Int32
	declare function open lib "c" ( path as CStringView, flags as Int32 ) as Int32
	declare function close lib "c" ( fd as Int32 ) as Int32
	declare function read lib "c" ( fd as Int32, bytes as Byte[const 1] mutable, count as UInt64 ) as Int64
	declare function lseek lib "c" ( fd as Int32, offset as Int64, whence as Int32 ) as Int64
	declare function mmap lib "c" ( addr as Handle, length as UInt64, prot as Int32, flags as Int32, fd as Int32, offset as Int64 ) as Handle
	declare function munmap lib "c" ( addr as Handle, length as UInt64 ) as Int32

	' Nanoseconds of a clock
	unsafe function clock_nanos( clock_id as Int32 ) as Int64
		var ts = Timespec( )
		_ = clock_gettime( clock_id, ts )
		return ts.sec * 1000000000 + ts.nsec
	endfunction

	' Maps the whole of a file, to read.  An empty file has no memory.  Gives 0,
	' or the errno of what failed
	unsafe function map_file( readonly path as CStringView, memory as Handle mutable, count as Int64 mutable ) as Int32
		' O_RDONLY and O_CLOEXEC
		var flags = 524288 as Int32
		if std.target.os = "macos" then
			flags = 16777216 as Int32
		endif
		var fd = open( path, flags )
		if fd < 0 as Int32 then
			return __Errno( )
		endif
		' A directory cannot be read, and an empty file cannot be mapped
		var probe as Byte[const 1]
		var got = read( fd, probe, 1 as UInt64 )
		if got <= 0 then
			var code = 0 as Int32
			if got < 0 then
				code = __Errno( )
			endif
			_ = close( fd )
			return code
		endif
		' SEEK_END
		var size = lseek( fd, 0, 2 as Int32 )
		if size < 0 then
			var code = __Errno( )
			_ = close( fd )
			return code
		endif
		' PROT_READ, MAP_PRIVATE
		var address = mmap( __AddressHandle( 0 ), size as UInt64, 1 as Int32, 2 as Int32, fd, 0 )
		if std.sys.address( address ) = -1 then
			var code = __Errno( )
			_ = close( fd )
			return code
		endif
		_ = close( fd )
		memory = address
		count = size
		return 0 as Int32
	endfunction

	unsafe function unmap_file( memory as Handle, count as Int64 )
		_ = munmap( memory, count as UInt64 )
	endfunction

	' For std.io.File.  open takes the mode as a variable argument, which Apple's
	' AArch64 puts on the stack, after the six registers that are left
	declare function open_mode lib "c" alias "open" ( path as CStringView, flags as Int32, mode as Int32 ) as Int32
	declare function open_mode_apple_arm lib "c" alias "open" ( path as CStringView, flags as Int32, a as Int64, b as Int64, c as Int64, d as Int64, e as Int64, f as Int64, mode as Int64 ) as Int32
	declare function read_units lib "c" alias "read" ( fd as Int32, units as Char8[] mutable, count as UInt64 ) as Int64
	declare function write_units lib "c" alias "write" ( fd as Int32, units as Char8[], count as UInt64 ) as Int64
	declare function isatty lib "c" ( fd as Int32 ) as Int32
	declare function read_bytes lib "c" alias "read" ( fd as Int32, bytes as Byte[] mutable, count as UInt64 ) as Int64
	declare function write_bytes lib "c" alias "write" ( fd as Int32, bytes as Byte[], count as UInt64 ) as Int64
	declare function fsync lib "c" ( fd as Int32 ) as Int32

	' Opens a file.  A new one can be read and written by all that the umask
	' lets.  Gives -1 when it fails, with errno set
	unsafe function open_file( readonly path as CStringView, flags as Int32 ) as Int32
		when std.target.os = "macos" and std.target.arch = "aarch64" then
			return open_mode_apple_arm( path, flags, 0, 0, 0, 0, 0, 0, 438 )
		else
			return open_mode( path, flags, 438 as Int32 )
		endwhen
	endfunction

	' For the threads of std.task and std.signal
	declare function pthread_mutex_init lib "c" ( mutex as Handle, attributes as Handle ) as Int32
	declare function pthread_mutex_lock lib "c" ( mutex as Handle ) as Int32
	declare function pthread_mutex_unlock lib "c" ( mutex as Handle ) as Int32
	declare function pthread_create lib "c" ( thread as Handle mutable, attributes as Handle, start as cfunction( argument as Handle ) as Handle, argument as Handle ) as Int32
	declare function pthread_detach lib "c" ( thread as Handle ) as Int32
	declare function getpid lib "c" ( ) as Int32
	declare function abort lib "c" ( )
	declare function calloc lib "c" ( count as UInt64, size as UInt64 ) as Handle
	declare function free lib "c" ( memory as Handle )

	declare function getenv lib "c" ( name as CStringView ) as Handle
	declare function readlink lib "c" ( path as CStringView, units as Char8[] mutable, size as UInt64 ) as Int64
	declare function closedir lib "c" ( dir as Handle ) as Int32

	' The text of an environment variable, and whether it is set
	unsafe function environment( name as CStringView, value as String mutable ) as Boolean
		var text = getenv( name )
		if is_null( text ) then
			return false
		endif
		value = __TextAt( text )
		return true
	endfunction

	' Why something failed, from its errno
	unsafe function error_text( code as Int32 ) as String
		return __TextAt( __StrError( code ) )
	endfunction

endnamespace

namespace std.platform.linux

	' For std.io.File.  Where off_t can be 32 bits, these are the functions for
	' files of any size
	declare function open64 lib "c" ( path as CStringView, flags as Int32, mode as Int32 ) as Int32
	declare function lseek lib "c" ( fd as Int32, offset as Int64, whence as Int32 ) as Int64
	declare function lseek64 lib "c" ( fd as Int32, offset as Int64, whence as Int32 ) as Int64
	declare function pread lib "c" ( fd as Int32, bytes as Byte[] mutable, count as UInt64, offset as Int64 ) as Int64
	declare function pwrite lib "c" ( fd as Int32, bytes as Byte[], count as UInt64, offset as Int64 ) as Int64
	declare function pread64 lib "c" ( fd as Int32, bytes as Byte[] mutable, count as UInt32, offset as Int64 ) as Int32
	declare function pwrite64 lib "c" ( fd as Int32, bytes as Byte[], count as UInt32, offset as Int64 ) as Int32
	declare function ftruncate lib "c" ( fd as Int32, size as Int64 ) as Int32
	declare function ftruncate64 lib "c" ( fd as Int32, size as Int64 ) as Int32
	declare function fdatasync lib "c" ( fd as Int32 ) as Int32

	declare function errno_location lib "c" alias "__errno_location" ( ) as Handle
	declare function clock_gettime64 lib "c" alias "__clock_gettime64" ( clock_id as Int32, ts as posix.Timespec mutable ) as Int32
	declare function opendir lib "c" ( path as CStringView ) as Handle
	declare function readdir lib "c" ( dir as Handle ) as Handle
	declare function readdir64 lib "c" ( dir as Handle ) as Handle
	declare function strlen lib "c" ( text as Handle ) as UInt64

	' The bytes of the next entry's name and its d_type.  Gives false at the end
	' and when reading fails, which errno tells apart when it was 0 before
	unsafe function next_entry( dir as Handle, name as Byte[] mutable, kind as Int32 mutable ) as Boolean
		var entry = __AddressHandle( 0 )
		when std.target.arch = "arm" or std.target.arch = "armeb" or std.target.arch = "thumb" or std.target.arch = "thumbeb" or std.target.arch = "i386" or std.target.arch = "mips" or std.target.arch = "mipsel" or std.target.arch = "powerpc" or std.target.arch = "powerpcle" or std.target.arch = "sparc" then
			entry = readdir64( dir )
		else
			entry = readdir( dir )
		endwhen
		if is_null( entry ) then
			return false
		endif
		' d_type and d_name of struct dirent
		var type_of = std.sys.view( Byte, std.sys.offset( entry, 18 ), 1 )
		kind = type_of[0] as UInt8 as Int32
		var units = std.sys.offset( entry, 19 )
		std.copy_from_handle( units, strlen( units ) as Int64, name )
		return true
	endfunction

	' The name of the next entry of an open directory, and whether there is one
	unsafe function next_name( dir as Handle, name as String mutable ) as Boolean
		var entry = __AddressHandle( 0 )
		' The 32-bit targets have another function for entries of 64-bit files
		when std.target.arch = "arm" or std.target.arch = "armeb" or std.target.arch = "thumb" or std.target.arch = "thumbeb" or std.target.arch = "i386" or std.target.arch = "mips" or std.target.arch = "mipsel" or std.target.arch = "powerpc" or std.target.arch = "powerpcle" or std.target.arch = "sparc" then
			entry = readdir64( dir )
		else
			entry = readdir( dir )
		endwhen
		if is_null( entry ) then
			return false
		endif
		' d_name of struct dirent
		name = __TextAt( std.sys.offset( entry, 19 ) )
		return true
	endfunction

	unsafe function errno_address( ) as Handle
		return errno_location( )
	endfunction

	' The 32-bit targets whose time_t is a long have another function for a
	' 64-bit one
	unsafe function clock_nanos( clock_id as Int32 ) as Int64
		when std.target.arch = "arm" or std.target.arch = "armeb" or std.target.arch = "thumb" or std.target.arch = "thumbeb" or std.target.arch = "i386" or std.target.arch = "mips" or std.target.arch = "mipsel" or std.target.arch = "powerpc" or std.target.arch = "powerpcle" or std.target.arch = "sparc" then
			var ts = posix.Timespec( )
			_ = clock_gettime64( clock_id, ts )
			return ts.sec * 1000000000 + ts.nsec
		else
			return posix.clock_nanos( clock_id )
		endwhen
	endfunction

	' CLOCK_MONOTONIC
	unsafe function monotonic_nanos( ) as Int64
		return clock_nanos( 1 as Int32 )
	endfunction

	' CLOCK_REALTIME
	unsafe function realtime_nanos( ) as Int64
		return clock_nanos( 0 as Int32 )
	endfunction

endnamespace

namespace std.platform.macos

	declare function errno_location lib "c" alias "__error" ( ) as Handle
	declare function opendir_arm lib "c" alias "opendir" ( path as CStringView ) as Handle
	declare function readdir_arm lib "c" alias "readdir" ( dir as Handle ) as Handle
	' On x86_64 the plain names are those of the old struct dirent
	declare function opendir_x86 lib "c" alias "opendir$INODE64" ( path as CStringView ) as Handle
	' off_t is always 64 bits
	declare function lseek lib "c" ( fd as Int32, offset as Int64, whence as Int32 ) as Int64
	declare function pread lib "c" ( fd as Int32, bytes as Byte[] mutable, count as UInt64, offset as Int64 ) as Int64
	declare function pwrite lib "c" ( fd as Int32, bytes as Byte[], count as UInt64, offset as Int64 ) as Int64
	declare function ftruncate lib "c" ( fd as Int32, size as Int64 ) as Int32
	declare function readdir_x86 lib "c" alias "readdir$INODE64" ( dir as Handle ) as Handle

	unsafe function opendir( path as CStringView ) as Handle
		when std.target.arch = "x86_64" then
			return opendir_x86( path )
		else
			return opendir_arm( path )
		endwhen
	endfunction

	unsafe function next_name( dir as Handle, name as String mutable ) as Boolean
		var entry = __AddressHandle( 0 )
		when std.target.arch = "x86_64" then
			entry = readdir_x86( dir )
		else
			entry = readdir_arm( dir )
		endwhen
		if is_null( entry ) then
			return false
		endif
		' d_name of struct dirent
		name = __TextAt( std.sys.offset( entry, 21 ) )
		return true
	endfunction

	unsafe function errno_address( ) as Handle
		return errno_location( )
	endfunction

	' CLOCK_MONOTONIC_RAW, which is what C++'s steady_clock uses, as the task
	' runtime waits until times of this clock
	unsafe function monotonic_nanos( ) as Int64
		return posix.clock_nanos( 4 as Int32 )
	endfunction

	' CLOCK_REALTIME
	unsafe function realtime_nanos( ) as Int64
		return posix.clock_nanos( 0 as Int32 )
	endfunction

endnamespace

namespace std.platform.windows

	declare function errno_location lib "c" alias "_errno" ( ) as Handle
	declare function QueryPerformanceCounter lib "kernel32" ( value as Int64 mutable ) as Int32
	declare function QueryPerformanceFrequency lib "kernel32" ( value as Int64 mutable ) as Int32
	declare function GetSystemTimePreciseAsFileTime lib "kernel32" ( value as UInt64 mutable )
	declare function CreateFileA lib "kernel32" ( path as CStringView, access as UInt32, share as UInt32, security as Handle, creation as UInt32, flags as UInt32, template as Handle ) as Handle
	declare function GetFileSizeEx lib "kernel32" ( file as Handle, size as Int64 mutable ) as Int32
	declare function CreateFileMappingA lib "kernel32" ( file as Handle, security as Handle, protect as UInt32, size_high as UInt32, size_low as UInt32, name as Handle ) as Handle
	declare function MapViewOfFile lib "kernel32" ( mapping as Handle, access as UInt32, offset_high as UInt32, offset_low as UInt32, count as UInt64 ) as Handle
	declare function UnmapViewOfFile lib "kernel32" ( memory as Handle ) as Int32
	declare function CloseHandle lib "kernel32" ( handle as Handle ) as Int32

	' For std.io.File, the C runtime's descriptors
	declare function open_mode lib "c" alias "_open" ( path as CStringView, flags as Int32, mode as Int32 ) as Int32
	declare function read_units lib "c" alias "_read" ( fd as Int32, units as Char8[] mutable, count as UInt32 ) as Int32
	declare function write_units lib "c" alias "_write" ( fd as Int32, units as Char8[], count as UInt32 ) as Int32
	declare function close lib "c" alias "_close" ( fd as Int32 ) as Int32
	declare function lseek lib "c" alias "_lseeki64" ( fd as Int32, offset as Int64, whence as Int32 ) as Int64
	declare function isatty lib "c" alias "_isatty" ( fd as Int32 ) as Int32
	declare function read_bytes lib "c" alias "_read" ( fd as Int32, bytes as Byte[] mutable, count as UInt32 ) as Int32
	declare function write_bytes lib "c" alias "_write" ( fd as Int32, bytes as Byte[], count as UInt32 ) as Int32
	declare function chsize lib "c" alias "_chsize_s" ( fd as Int32, size as Int64 ) as Int32
	declare function commit lib "c" alias "_commit" ( fd as Int32 ) as Int32
	declare function GetLastError lib "kernel32" ( ) as UInt32
	declare function FormatMessageA lib "kernel32" ( flags as UInt32, source as Handle, code as UInt32, language as UInt32, units as Char8[] mutable, size as UInt32, arguments as Handle ) as UInt32

	unsafe function errno_address( ) as Handle
		return errno_location( )
	endfunction

	unsafe function monotonic_nanos( ) as Int64
		var counter = 0
		var frequency = 0
		_ = QueryPerformanceCounter( counter )
		_ = QueryPerformanceFrequency( frequency )
		return ( ( counter as Int128 ) * ( 1000000000 as Int128 ) / ( frequency as Int128 ) ) as Int64
	endfunction

	' FILETIME is in 100ns from 1601-01-01, which is 11644473600 seconds before
	' 1970-01-01
	unsafe function realtime_nanos( ) as Int64
		var ticks = 0 as UInt64
		GetSystemTimePreciseAsFileTime( ticks )
		return ( ( ticks as Int64 ) - 116444736000000000 ) * 100
	endfunction

	' Maps the whole of a file, to read.  An empty file has no memory.  Gives 0,
	' or the error code of what failed
	unsafe function map_file( readonly path as CStringView, memory as Handle mutable, count as Int64 mutable ) as Int32
		' GENERIC_READ, shared with all, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL
		var file = CreateFileA( path, 2147483648 as UInt32, 7 as UInt32, __AddressHandle( 0 ), 3 as UInt32, 128 as UInt32, __AddressHandle( 0 ) )
		if std.sys.address( file ) = -1 then
			return GetLastError( ) as Int32
		endif
		var size = 0
		if GetFileSizeEx( file, size ) = 0 as Int32 then
			var code = GetLastError( ) as Int32
			_ = CloseHandle( file )
			return code
		endif
		if size = 0 then
			_ = CloseHandle( file )
			return 0 as Int32
		endif
		' PAGE_READONLY, then FILE_MAP_READ.  The view stays when both are closed
		var mapping = CreateFileMappingA( file, __AddressHandle( 0 ), 2 as UInt32, 0 as UInt32, 0 as UInt32, __AddressHandle( 0 ) )
		if is_null( mapping ) then
			var code = GetLastError( ) as Int32
			_ = CloseHandle( file )
			return code
		endif
		var view = MapViewOfFile( mapping, 4 as UInt32, 0 as UInt32, 0 as UInt32, 0 as UInt64 )
		var code = GetLastError( ) as Int32
		_ = CloseHandle( mapping )
		_ = CloseHandle( file )
		if is_null( view ) then
			return code
		endif
		memory = view
		count = size
		return 0 as Int32
	endfunction

	unsafe function unmap_file( memory as Handle, count as Int64 )
		_ = UnmapViewOfFile( memory )
	endfunction

	' Why something failed, from its error code
	unsafe function error_text( code as Int32 ) as String
		var units as Char8[]
		units.resize( 512 )
		' From the system, without inserts, on one line
		var count = FormatMessageA( 4863 as UInt32, __AddressHandle( 0 ), code as UInt32, 0 as UInt32, units, 512 as UInt32, __AddressHandle( 0 ) )
		units.resize( count as Int64 )
		return __DecodeLossy( units )
	endfunction

endnamespace

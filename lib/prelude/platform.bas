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

	declare function clock_gettime lib "c" ( clock_id as Int32, ts as std.platform.posix.Timespec mutable ) as Int32
	declare function open lib "c" ( path as CStringView, flags as Int32 ) as Int32
	declare function close lib "c" ( fd as Int32 ) as Int32
	declare function read lib "c" ( fd as Int32, bytes as Byte[const 1] mutable, count as UInt64 ) as Int64
	declare function lseek lib "c" ( fd as Int32, offset as Int64, whence as Int32 ) as Int64
	declare function mmap lib "c" ( addr as Handle, length as UInt64, prot as Int32, flags as Int32, fd as Int32, offset as Int64 ) as Handle
	declare function munmap lib "c" ( addr as Handle, length as UInt64 ) as Int32

	' Nanoseconds of a clock
	unsafe function clock_nanos( clock_id as Int32 ) as Int64
		var ts = std.platform.posix.Timespec( )
		_ = std.platform.posix.clock_gettime( clock_id, ts )
		return ts.sec * 1000000000 + ts.nsec
	endfunction

	' Maps the whole of a file, to read.  An empty file has no memory.  Gives 0,
	' or the errno of what failed
	unsafe function map_file( readonly path as CStringView, memory as Handle mutable, count as Int64 mutable ) as Int32
		' O_RDONLY
		var fd = std.platform.posix.open( path, 0 as Int32 )
		if fd < 0 as Int32 then
			return __Errno( )
		endif
		' A directory cannot be read, and an empty file cannot be mapped
		var probe as Byte[const 1]
		var got = std.platform.posix.read( fd, probe, 1 as UInt64 )
		if got <= 0 then
			var code = 0 as Int32
			if got < 0 then
				code = __Errno( )
			endif
			_ = std.platform.posix.close( fd )
			return code
		endif
		' SEEK_END
		var size = std.platform.posix.lseek( fd, 0, 2 as Int32 )
		if size < 0 then
			var code = __Errno( )
			_ = std.platform.posix.close( fd )
			return code
		endif
		' PROT_READ, MAP_PRIVATE
		var address = std.platform.posix.mmap( __AddressHandle( 0 ), size as UInt64, 1 as Int32, 2 as Int32, fd, 0 )
		if std.sys.address( address ) = -1 then
			var code = __Errno( )
			_ = std.platform.posix.close( fd )
			return code
		endif
		_ = std.platform.posix.close( fd )
		memory = address
		count = size
		return 0 as Int32
	endfunction

	unsafe function unmap_file( memory as Handle, count as Int64 )
		_ = std.platform.posix.munmap( memory, count as UInt64 )
	endfunction

	' Why something failed, from its errno
	unsafe function error_text( code as Int32 ) as String
		return __TextAt( __StrError( code ) )
	endfunction

endnamespace

namespace std.platform.linux

	declare function errno_location lib "c" alias "__errno_location" ( ) as Handle
	declare function clock_gettime64 lib "c" alias "__clock_gettime64" ( clock_id as Int32, ts as std.platform.posix.Timespec mutable ) as Int32

	unsafe function errno_address( ) as Handle
		return std.platform.linux.errno_location( )
	endfunction

	' The 32-bit targets whose time_t is a long have another function for a
	' 64-bit one
	unsafe function clock_nanos( clock_id as Int32 ) as Int64
		when std.target.arch = "arm" or std.target.arch = "armeb" or std.target.arch = "thumb" or std.target.arch = "thumbeb" or std.target.arch = "i386" or std.target.arch = "mips" or std.target.arch = "mipsel" or std.target.arch = "powerpc" or std.target.arch = "powerpcle" or std.target.arch = "sparc" then
			var ts = std.platform.posix.Timespec( )
			_ = std.platform.linux.clock_gettime64( clock_id, ts )
			return ts.sec * 1000000000 + ts.nsec
		else
			return std.platform.posix.clock_nanos( clock_id )
		endwhen
	endfunction

	' CLOCK_MONOTONIC
	unsafe function monotonic_nanos( ) as Int64
		return std.platform.linux.clock_nanos( 1 as Int32 )
	endfunction

	' CLOCK_REALTIME
	unsafe function realtime_nanos( ) as Int64
		return std.platform.linux.clock_nanos( 0 as Int32 )
	endfunction

endnamespace

namespace std.platform.macos

	declare function errno_location lib "c" alias "__error" ( ) as Handle

	unsafe function errno_address( ) as Handle
		return std.platform.macos.errno_location( )
	endfunction

	' CLOCK_MONOTONIC_RAW, which is what C++'s steady_clock uses, as the task
	' runtime waits until times of this clock
	unsafe function monotonic_nanos( ) as Int64
		return std.platform.posix.clock_nanos( 4 as Int32 )
	endfunction

	' CLOCK_REALTIME
	unsafe function realtime_nanos( ) as Int64
		return std.platform.posix.clock_nanos( 0 as Int32 )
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
	declare function GetLastError lib "kernel32" ( ) as UInt32
	declare function FormatMessageA lib "kernel32" ( flags as UInt32, source as Handle, code as UInt32, language as UInt32, units as Char8[] mutable, size as UInt32, arguments as Handle ) as UInt32

	unsafe function errno_address( ) as Handle
		return std.platform.windows.errno_location( )
	endfunction

	unsafe function monotonic_nanos( ) as Int64
		var counter = 0
		var frequency = 0
		_ = std.platform.windows.QueryPerformanceCounter( counter )
		_ = std.platform.windows.QueryPerformanceFrequency( frequency )
		return ( ( counter as Int128 ) * ( 1000000000 as Int128 ) / ( frequency as Int128 ) ) as Int64
	endfunction

	' FILETIME is in 100ns from 1601-01-01, which is 11644473600 seconds before
	' 1970-01-01
	unsafe function realtime_nanos( ) as Int64
		var ticks = 0 as UInt64
		std.platform.windows.GetSystemTimePreciseAsFileTime( ticks )
		return ( ( ticks as Int64 ) - 116444736000000000 ) * 100
	endfunction

	' Maps the whole of a file, to read.  An empty file has no memory.  Gives 0,
	' or the error code of what failed
	unsafe function map_file( readonly path as CStringView, memory as Handle mutable, count as Int64 mutable ) as Int32
		' GENERIC_READ, shared with all, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL
		var file = std.platform.windows.CreateFileA( path, 2147483648 as UInt32, 7 as UInt32, __AddressHandle( 0 ), 3 as UInt32, 128 as UInt32, __AddressHandle( 0 ) )
		if std.sys.address( file ) = -1 then
			return std.platform.windows.GetLastError( ) as Int32
		endif
		var size = 0
		if std.platform.windows.GetFileSizeEx( file, size ) = 0 as Int32 then
			var code = std.platform.windows.GetLastError( ) as Int32
			_ = std.platform.windows.CloseHandle( file )
			return code
		endif
		if size = 0 then
			_ = std.platform.windows.CloseHandle( file )
			return 0 as Int32
		endif
		' PAGE_READONLY, then FILE_MAP_READ.  The view stays when both are closed
		var mapping = std.platform.windows.CreateFileMappingA( file, __AddressHandle( 0 ), 2 as UInt32, 0 as UInt32, 0 as UInt32, __AddressHandle( 0 ) )
		if is_null( mapping ) then
			var code = std.platform.windows.GetLastError( ) as Int32
			_ = std.platform.windows.CloseHandle( file )
			return code
		endif
		var view = std.platform.windows.MapViewOfFile( mapping, 4 as UInt32, 0 as UInt32, 0 as UInt32, 0 as UInt64 )
		var code = std.platform.windows.GetLastError( ) as Int32
		_ = std.platform.windows.CloseHandle( mapping )
		_ = std.platform.windows.CloseHandle( file )
		if is_null( view ) then
			return code
		endif
		memory = view
		count = size
		return 0 as Int32
	endfunction

	unsafe function unmap_file( memory as Handle, count as Int64 )
		_ = std.platform.windows.UnmapViewOfFile( memory )
	endfunction

	' Why something failed, from its error code
	unsafe function error_text( code as Int32 ) as String
		var units as Char8[]
		units.resize( 512 )
		' From the system, without inserts, on one line
		var count = std.platform.windows.FormatMessageA( 4863 as UInt32, __AddressHandle( 0 ), code as UInt32, 0 as UInt32, units, 512 as UInt32, __AddressHandle( 0 ) )
		units.resize( count as Int64 )
		return __DecodeLossy( units )
	endfunction

endnamespace

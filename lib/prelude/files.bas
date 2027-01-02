' ----------------------------------------------------------------------------
' Files
' ----------------------------------------------------------------------------
' Built on the system's file descriptors, with buffers of its own.  A failure, such as a file that does not exist or a full
' disk, throws a std.fs.FileSystemError, with what kind of failure it was, the
' system's code for it, and why as its message

namespace std.fs
	' What a failure was, the same on every system
	enum FileSystemErrorKind
		not_found
		already_exists
		permission_denied
		not_directory
		is_directory
		directory_not_empty
		invalid_path
		invalid_encoding
		name_too_long
		symbolic_link_loop
		cross_device
		read_only_file_system
		no_space
		resource_busy
		too_many_open_files
		sharing_violation
		unsupported_operation
		path_escapes_root
		io_error
	endenum

	' What was being done
	enum FileSystemOperation
		open
		close
		read
		write
		map
		remove
		' Making, converting or joining a path
		parse
		' Asking or changing where a file is read and written, or how long it is
		seek
		resize
		sync
		' Asking what a file is
		get_info
		' Reading the names in a directory
		list
		' Making a directory
		create
		rename
		replace
		current_directory
		set_current_directory
		' Making a hard or a symbolic link, and reading one
		link
		read_link
		' Finding what a path names, links and all
		resolve
		copy
		move
		' Finding a standard place, this program, or how full a file system is
		find
		get_space
	endenum

	' What native_code is a number of
	enum ErrorDomain
		errno
		win32
		ntstatus
	endenum

	' A failure of a file or of the file system.  source and destination are text
	' to show, and not always the exact path, and are empty when there is none
	class FileSystemError
		var kind = std.fs.FileSystemErrorKind.io_error
		var operation = std.fs.FileSystemOperation.open
		var source = ""
		var destination = ""
		var native_code = 0 as UInt64
		var native_domain = std.fs.ErrorDomain.errno
		private var text = ""

		function FileSystemError( )
		endfunction

		function FileSystemError( kind as std.fs.FileSystemErrorKind, operation as std.fs.FileSystemOperation, readonly source as String, native_code as UInt64, native_domain as std.fs.ErrorDomain, readonly message as String )
			self.kind = kind
			self.operation = operation
			self.source = source
			self.native_code = native_code
			self.native_domain = native_domain
			text = message
		endfunction

		function message( ) as String
			return text
		endfunction
	endclass

	' The kind of an errno.  Most numbers below 35 are the same everywhere
	function __ErrnoKind( code as Int32 ) as std.fs.FileSystemErrorKind
		switch code
		case 1, 13
			return std.fs.FileSystemErrorKind.permission_denied
		case 2
			return std.fs.FileSystemErrorKind.not_found
		case 16, 26
			return std.fs.FileSystemErrorKind.resource_busy
		case 17
			return std.fs.FileSystemErrorKind.already_exists
		case 18
			return std.fs.FileSystemErrorKind.cross_device
		case 20
			return std.fs.FileSystemErrorKind.not_directory
		case 21
			return std.fs.FileSystemErrorKind.is_directory
		case 23, 24
			return std.fs.FileSystemErrorKind.too_many_open_files
		case 28
			return std.fs.FileSystemErrorKind.no_space
		case 29
			' ESPIPE, such as a seek of a pipe
			return std.fs.FileSystemErrorKind.unsupported_operation
		case 30
			return std.fs.FileSystemErrorKind.read_only_file_system
		default
			when std.target.os = "windows" then
				switch code
				case 38
					return std.fs.FileSystemErrorKind.name_too_long
				case 41
					return std.fs.FileSystemErrorKind.directory_not_empty
				default
					return std.fs.FileSystemErrorKind.io_error
				endswitch
			elsewhen std.target.os = "macos" or std.target.arch = "sparc" or std.target.arch = "sparcv9" then
				' Linux on SPARC numbers these as BSD does
				switch code
				case 45
					return std.fs.FileSystemErrorKind.unsupported_operation
				case 62
					return std.fs.FileSystemErrorKind.symbolic_link_loop
				case 63
					return std.fs.FileSystemErrorKind.name_too_long
				case 66
					return std.fs.FileSystemErrorKind.directory_not_empty
				case 69
					return std.fs.FileSystemErrorKind.no_space
				default
					return std.fs.FileSystemErrorKind.io_error
				endswitch
			elsewhen std.target.arch = "mips" or std.target.arch = "mipsel" or std.target.arch = "mips64" or std.target.arch = "mips64el" then
				switch code
				case 78
					return std.fs.FileSystemErrorKind.name_too_long
				case 93
					return std.fs.FileSystemErrorKind.directory_not_empty
				case 90
					return std.fs.FileSystemErrorKind.symbolic_link_loop
				case 122
					return std.fs.FileSystemErrorKind.unsupported_operation
				case 1133
					return std.fs.FileSystemErrorKind.no_space
				default
					return std.fs.FileSystemErrorKind.io_error
				endswitch
			else
				switch code
				case 36
					return std.fs.FileSystemErrorKind.name_too_long
				case 39
					return std.fs.FileSystemErrorKind.directory_not_empty
				case 40
					return std.fs.FileSystemErrorKind.symbolic_link_loop
				case 95
					return std.fs.FileSystemErrorKind.unsupported_operation
				case 122
					return std.fs.FileSystemErrorKind.no_space
				default
					return std.fs.FileSystemErrorKind.io_error
				endswitch
			endwhen
		endswitch
	endfunction

	' The kind of a Win32 error
	function __Win32Kind( code as Int32 ) as std.fs.FileSystemErrorKind
		switch code
		case 2, 3
			return std.fs.FileSystemErrorKind.not_found
		case 4
			return std.fs.FileSystemErrorKind.too_many_open_files
		case 5
			return std.fs.FileSystemErrorKind.permission_denied
		case 32, 33
			return std.fs.FileSystemErrorKind.sharing_violation
		case 123
			return std.fs.FileSystemErrorKind.invalid_path
		case 206
			return std.fs.FileSystemErrorKind.name_too_long
		default
			return std.fs.FileSystemErrorKind.io_error
		endswitch
	endfunction

	' How the message of a failure starts
	function __FailedText( operation as std.fs.FileSystemOperation ) as String
		switch operation
		case std.fs.FileSystemOperation.open
			return "Cannot open "
		case std.fs.FileSystemOperation.close
			return "Cannot close "
		case std.fs.FileSystemOperation.read
			return "Cannot read "
		case std.fs.FileSystemOperation.write
			return "Cannot write "
		case std.fs.FileSystemOperation.map
			return "Cannot map "
		case std.fs.FileSystemOperation.remove
			return "Cannot delete "
		case std.fs.FileSystemOperation.parse
			return "Cannot use path "
		case std.fs.FileSystemOperation.seek
			return "Cannot seek "
		case std.fs.FileSystemOperation.resize
			return "Cannot resize "
		case std.fs.FileSystemOperation.sync
			return "Cannot sync "
		case std.fs.FileSystemOperation.get_info
			return "Cannot get information about "
		case std.fs.FileSystemOperation.list
			return "Cannot list "
		case std.fs.FileSystemOperation.create
			return "Cannot create directory "
		case std.fs.FileSystemOperation.rename
			return "Cannot rename "
		case std.fs.FileSystemOperation.replace
			return "Cannot replace with "
		case std.fs.FileSystemOperation.set_current_directory
			return "Cannot change the current directory to "
		case std.fs.FileSystemOperation.link
			return "Cannot make the link "
		case std.fs.FileSystemOperation.read_link
			return "Cannot read the link "
		case std.fs.FileSystemOperation.resolve
			return "Cannot resolve "
		case std.fs.FileSystemOperation.copy
			return "Cannot copy "
		case std.fs.FileSystemOperation.move
			return "Cannot move "
		case std.fs.FileSystemOperation.find
			return "Cannot find "
		case std.fs.FileSystemOperation.get_space
			return "Cannot get the space of "
		case std.fs.FileSystemOperation.current_directory
			' Names no path
			return "Cannot get the current directory"
		endswitch
	endfunction
endnamespace

declare function __CopyUnits lib "c" alias "memcpy" ( into as Handle, from as Handle, count as UInt64 ) as Handle
declare function __Remove lib "c" alias "remove" ( path as std.CStringView ) as Int32
declare function __PError lib "c" alias "perror" ( text as std.CString )
declare function __StrError lib "c" alias "strerror" ( code as Int32 ) as Handle
declare function __StrLen lib "c" alias "strlen" ( text as Handle ) as UInt64
declare function __UnitsToBytes lib "c" alias "memcpy" ( bytes as Byte[] mutable, units as Char8[], count as UInt64 ) as Handle
declare function __WriteFile lib "c" alias "write" ( file as Int32, bytes as Byte[], count as UInt64 ) as Int64
declare function __ReadStandardInput lib "c" alias "read" ( file as Int32, units as Char8[] mutable, count as UInt64 ) as Int64

' Where C's errno is
unsafe function __ErrnoLocation( ) as Handle
	when std.target.os = "windows" then
		return std.platform.windows.errno_address( )
	elsewhen std.target.os = "macos" then
		return std.platform.macos.errno_address( )
	else
		return std.platform.linux.errno_address( )
	endwhen
endfunction

' Current C errno value
unsafe function __Errno( ) as Int32
	var code as Int32[]
	std.copy_from_handle( __ErrnoLocation( ), 1, code )
	return code[0]
endfunction

' Throws a FileSystemError for what failed on path with the given C errno code
unsafe function __FileFailedCode( operation as std.fs.FileSystemOperation, readonly path as String, code as Int32 )
	var reason = __StrError( code )
	var units as Char8[]
	std.copy_from_handle( reason, __StrLen( reason ) as Int64, units )
	throw std.fs.FileSystemError( std.fs.__ErrnoKind( code ), operation, path, code as UInt64, std.fs.ErrorDomain.errno, std.fs.__FailedText( operation ) + path + ": " + __DecodeLossy( units ) )
endfunction

' Throws a FileSystemError for what failed on path, with C's errno and reason.
' errno is read first, as other calls can change it
unsafe function __FileFailed( operation as std.fs.FileSystemOperation, readonly path as String )
	__FileFailedCode( operation, path, __Errno( ) )
endfunction

' The system calls of std.io.File

function __Is32Bit( ) as Boolean
	return std.target.arch = "arm" or std.target.arch = "armeb" or std.target.arch = "thumb" or std.target.arch = "thumbeb" or std.target.arch = "i386" or std.target.arch = "mips" or std.target.arch = "mipsel" or std.target.arch = "powerpc" or std.target.arch = "powerpcle" or std.target.arch = "sparc"
endfunction

unsafe function __OpenFile( readonly path as std.CStringView, flags as Int32 ) as Int32
	when std.target.os = "windows" then
		' _S_IREAD and _S_IWRITE
		return std.platform.windows.open_mode( path, flags, 384 as Int32 )
	elsewhen std.target.os = "linux" and __Is32Bit( ) then
		return std.platform.linux.open64( path, flags, 438 as Int32 )
	else
		return std.platform.posix.open_file( path, flags )
	endwhen
endfunction

' Up to count units, which is at most the size of units.  0 at the end, and -1
' when it fails
unsafe function __ReadUnits( fd as Int32, units as Char8[] mutable, count as Int64 ) as Int64
	when std.target.os = "windows" then
		return std.platform.windows.read_units( fd, units, count as UInt32 ) as Int64
	else
		return std.platform.posix.read_units( fd, units, count as UInt64 )
	endwhen
endfunction

unsafe function __CloseFile( fd as Int32 ) as Int32
	when std.target.os = "windows" then
		return std.platform.windows.close( fd )
	else
		return std.platform.posix.close( fd )
	endwhen
endfunction

' Moves where the next read or write is.  whence is 0 from the start, 1 from
' where it is and 2 from the end.  Gives where it is then, or -1
unsafe function __SeekFile( fd as Int32, offset as Int64, whence as Int32 ) as Int64
	when std.target.os = "windows" then
		return std.platform.windows.lseek( fd, offset, whence )
	elsewhen std.target.os = "macos" then
		return std.platform.macos.lseek( fd, offset, whence )
	elsewhen __Is32Bit( ) then
		return std.platform.linux.lseek64( fd, offset, whence )
	else
		return std.platform.linux.lseek( fd, offset, whence )
	endwhen
endfunction

' The most bytes one call of the system takes
function __CallSize( size as Int64 ) as Int64
	if size > 1073741824 then
		return 1073741824
	endif
	return size
endfunction

' One read into bytes.  Gives how many were read, 0 at the end, or -1
unsafe function __ReadBytes( fd as Int32, bytes as Byte[] mutable ) as Int64
	when std.target.os = "windows" then
		return std.platform.windows.read_bytes( fd, bytes, __CallSize( bytes.size( ) ) as UInt32 ) as Int64
	else
		return std.platform.posix.read_bytes( fd, bytes, __CallSize( bytes.size( ) ) as UInt64 )
	endwhen
endfunction

unsafe function __WriteBytes( fd as Int32, readonly bytes as Byte[] ) as Int64
	when std.target.os = "windows" then
		return std.platform.windows.write_bytes( fd, bytes, __CallSize( bytes.size( ) ) as UInt32 ) as Int64
	else
		return std.platform.posix.write_bytes( fd, bytes, __CallSize( bytes.size( ) ) as UInt64 )
	endwhen
endfunction

' The same at offset, without moving where the file is.  Not on Windows
unsafe function __ReadBytesAt( fd as Int32, bytes as Byte[] mutable, offset as Int64 ) as Int64
	when std.target.os = "macos" then
		return std.platform.macos.pread( fd, bytes, __CallSize( bytes.size( ) ) as UInt64, offset )
	elsewhen std.target.os = "linux" and __Is32Bit( ) then
		return std.platform.linux.pread64( fd, bytes, __CallSize( bytes.size( ) ) as UInt32, offset ) as Int64
	elsewhen std.target.os = "linux" then
		return std.platform.linux.pread( fd, bytes, __CallSize( bytes.size( ) ) as UInt64, offset )
	else
		return -1
	endwhen
endfunction

unsafe function __WriteBytesAt( fd as Int32, readonly bytes as Byte[], offset as Int64 ) as Int64
	when std.target.os = "macos" then
		return std.platform.macos.pwrite( fd, bytes, __CallSize( bytes.size( ) ) as UInt64, offset )
	elsewhen std.target.os = "linux" and __Is32Bit( ) then
		return std.platform.linux.pwrite64( fd, bytes, __CallSize( bytes.size( ) ) as UInt32, offset ) as Int64
	elsewhen std.target.os = "linux" then
		return std.platform.linux.pwrite( fd, bytes, __CallSize( bytes.size( ) ) as UInt64, offset )
	else
		return -1
	endwhen
endfunction

' Gives 0, or the errno of what failed
unsafe function __ResizeFile( fd as Int32, size as Int64 ) as Int32
	when std.target.os = "windows" then
		return std.platform.windows.chsize( fd, size )
	else
		var result = 0 as Int32
		when std.target.os = "macos" then
			result = std.platform.macos.ftruncate( fd, size )
		elsewhen __Is32Bit( ) then
			result = std.platform.linux.ftruncate64( fd, size )
		else
			result = std.platform.linux.ftruncate( fd, size )
		endwhen
		if result <> 0 as Int32 then
			return __Errno( )
		endif
		return 0 as Int32
	endwhen
endfunction

' data_only leaves out what is not needed to read the data back
unsafe function __SyncFile( fd as Int32, data_only as Boolean ) as Int32
	var result = 0 as Int32
	when std.target.os = "windows" then
		result = std.platform.windows.commit( fd )
	elsewhen std.target.os = "linux" then
		if data_only then
			result = std.platform.linux.fdatasync( fd )
		else
			result = std.platform.posix.fsync( fd )
		endif
	else
		result = std.platform.posix.fsync( fd )
	endwhen
	if result <> 0 as Int32 then
		return __Errno( )
	endif
	return 0 as Int32
endfunction

unsafe function __IsTerminal( fd as Int32 ) as Boolean
	when std.target.os = "windows" then
		return std.platform.windows.isatty( fd ) <> 0 as Int32
	else
		return std.platform.posix.isatty( fd ) <> 0 as Int32
	endwhen
endfunction

' Writes count units from memory, as many calls as it takes.  done is how many
' were written.  Gives 0, or the errno of what failed
unsafe function __WriteFrom( fd as Int32, from as Handle, count as Int64, done as Int64 mutable ) as Int32
	done = 0
	while done < count
		' No system takes more than this in one call
		var size = count - done
		if size > 1073741824 then
			size = 1073741824
		endif
		' The view is passed as it is, as a var of it would be a copy
		var start = std.sys.offset( from, done )
		var written = 0
		when std.target.os = "windows" then
			written = std.platform.windows.write_units( fd, std.sys.view( Char8, start, size ), size as UInt32 ) as Int64
		else
			written = std.platform.posix.write_units( fd, std.sys.view( Char8, start, size ), size as UInt64 )
		endwhen
		if written < 0 then
			var code = __Errno( )
			' EINTR
			if code <> 4 as Int32 then
				return code
			endif
		elseif written = 0 then
			' EIO.  Trying again might never end
			return 5 as Int32
		else
			done = done + written
		endif
	wend
	return 0 as Int32
endfunction

' The system's flags of open.  access is 0 to read, 1 to write and 2 for both.
' The file is not given to a program that this one runs, other than on Windows.
' Gives -1 when no_follow is not supported
function __NativeOpenFlags( access as Int32, create as Boolean, exclusive as Boolean, truncate as Boolean, append as Boolean, no_follow as Boolean ) as Int32
	var create_flag = 64 as Int32
	var exclusive_flag = 128 as Int32
	var truncate_flag = 512 as Int32
	var append_flag = 1024 as Int32
	var no_follow_flag = 131072 as Int32
	var always = 524288 as Int32
	when std.target.os = "windows" then
		create_flag = 256 as Int32
		exclusive_flag = 1024 as Int32
		append_flag = 8 as Int32
		no_follow_flag = -1 as Int32
		' _O_BINARY
		always = 32768 as Int32
	elsewhen std.target.os = "macos" then
		create_flag = 512 as Int32
		exclusive_flag = 2048 as Int32
		truncate_flag = 1024 as Int32
		append_flag = 8 as Int32
		no_follow_flag = 256 as Int32
		always = 16777216 as Int32
	elsewhen std.target.arch = "mips" or std.target.arch = "mipsel" or std.target.arch = "mips64" or std.target.arch = "mips64el" then
		create_flag = 256 as Int32
		exclusive_flag = 1024 as Int32
		append_flag = 8 as Int32
	elsewhen std.target.arch = "sparc" or std.target.arch = "sparcv9" then
		create_flag = 512 as Int32
		exclusive_flag = 2048 as Int32
		truncate_flag = 1024 as Int32
		append_flag = 8 as Int32
		always = 4194304 as Int32
	elsewhen std.target.arch = "arm" or std.target.arch = "armeb" or std.target.arch = "thumb" or std.target.arch = "thumbeb" or std.target.arch = "aarch64" or std.target.arch = "aarch64_be" or std.target.arch = "powerpc" or std.target.arch = "powerpcle" or std.target.arch = "powerpc64" or std.target.arch = "powerpc64le" then
		no_follow_flag = 32768 as Int32
	endwhen

	var flags = access | always
	if create then
		flags = flags | create_flag
	endif
	if exclusive then
		flags = flags | exclusive_flag
	endif
	if truncate then
		flags = flags | truncate_flag
	endif
	if append then
		flags = flags | append_flag
	endif
	if no_follow then
		if no_follow_flag < 0 as Int32 then
			return -1 as Int32
		endif
		flags = flags | no_follow_flag
	endif
	return flags
endfunction

' The flags of open for a mode of C's fopen, or -1 when it is not one
function __OpenFlags( readonly mode as String ) as Int32
	var units = mode.code_units( )
	if units.is_empty( ) then
		return -1 as Int32
	endif
	var update = false
	var exclusive = false
	foreach unit in units
		if unit = 43 as Char8 then
			update = true
		elseif unit = 120 as Char8 then
			exclusive = true
		endif
	next

	var writes = units[0] = 119 as Char8
	var appends = units[0] = 97 as Char8
	if not writes and not appends and units[0] <> 114 as Char8 then
		return -1 as Int32
	endif
	var access = 0 as Int32
	if writes or appends then
		access = 1 as Int32
	endif
	if update then
		access = 2 as Int32
	endif
	return __NativeOpenFlags( access, writes or appends, exclusive and ( writes or appends ), writes, appends, false )
endfunction

' The bytes of a file, mapped into memory to read, and unmapped when it ends.
' It can be moved but not copied
class __MemoryMap
	private var memory as Handle
	private var count = 0

	' No bytes
	function __MemoryMap( )
	endfunction

	unsafe function __MemoryMap( readonly path as std.CStringView )
		when std.target.os = "windows" then
			var code = std.platform.windows.map_file( path, memory, count )
			if code <> 0 as Int32 then
				var name = path.to_string_lossy( )
				throw std.fs.FileSystemError( std.fs.__Win32Kind( code ), std.fs.FileSystemOperation.map, name, code as UInt64, std.fs.ErrorDomain.win32, "Cannot map " + name + ": " + std.platform.windows.error_text( code ) )
			endif
		else
			var code = std.platform.posix.map_file( path, memory, count )
			if code <> 0 as Int32 then
				var name = path.to_string_lossy( )
				throw std.fs.FileSystemError( std.fs.__ErrnoKind( code ), std.fs.FileSystemOperation.map, name, code as UInt64, std.fs.ErrorDomain.errno, "Cannot map " + name + ": " + std.platform.posix.error_text( code ) )
			endif
		endwhen
	endfunction

	unsafe function ~__MemoryMap( )
		if not std.is_null( memory ) then
			when std.target.os = "windows" then
				std.platform.windows.unmap_file( memory, count )
			else
				std.platform.posix.unmap_file( memory, count )
			endwhen
		endif
	endfunction

	' Where the bytes are, which is null when there are none
	unsafe function data( ) as Handle
		return memory
	endfunction

	function size( ) as Int64
		return count
	endfunction
endclass

' The text of a C string
unsafe function __TextAt( text as Handle ) as String
	var units as Char8[]
	std.copy_from_handle( text, __StrLen( text ) as Int64, units )
	return __DecodeLossy( units )
endfunction

' The units as bytes, without looking at them
unsafe function __AsBytes( readonly units as Char8[] ) as Byte[]
	var bytes as Byte[]
	bytes.resize( units.size( ) )
	if units.size( ) > 0 then
		__UnitsToBytes( bytes, units, units.size( ) as UInt64 )
	endif
	return bytes
endfunction

' File input and output
namespace std.io

	' An open file, which is closed when it ends.  It can be moved but not copied.
	' Use OpenRead, OpenWrite or OpenAppend to open one
	' Where an offset of File.seek counts from
	enum SeekOrigin
		start
		current
		end
	endenum

	class File
		' The descriptor and 1, so that no file is a null Handle
		private var file as Handle
		private var path as String
		' What has been read from the file but not given yet, from position on
		private var buffer as Char8[]
		private var given = 0
		private var ended = false
		' What has been written but not given to the system yet: the first used
		' units of pending, which is made at the first write
		private var pending as Char8[]
		private var used = 0
		' What is written to a terminal is given to it at each new line
		private var terminal = false
		' Whether it has a position, which a pipe and a terminal do not
		private var seekable = false
		' Whether every write goes at the end
		private var appending = false

		' A file that is not open, such as what take( ) leaves
		function File( )
		endfunction

		unsafe function File( readonly path as CStringView, readonly mode as String )
			pre( not path.is_null( ), "file path cannot be null" )
			self.path = path.to_string_lossy( )
			var flags = __OpenFlags( mode )
			if flags < 0 as Int32 then
				' EINVAL
				__FileFailedCode( std.fs.FileSystemOperation.open, self.path, 22 as Int32 )
			endif
			var fd = __OpenFile( path, flags )
			if fd < 0 as Int32 then
				__FileFailed( std.fs.FileSystemOperation.open, self.path )
			endif
			__Adopt( fd, mode.code_units( )[0] = 97 as Char8 )
		endfunction

		' Takes over an open descriptor, for a File that is not open.  The path
		' is only for messages
		unsafe function __Adopt( fd as Int32, appends as Boolean )
			file = std.sys.to_handle( fd as Int64 + 1 )
			terminal = __IsTerminal( fd )
			seekable = not terminal and __SeekFile( fd, 0, 1 as Int32 ) >= 0
			appending = appends
		endfunction

		' For std.fs, whose functions take an open File
		unsafe function __Descriptor( ) as Int32
			return descriptor( )
		endfunction

		function __Path( ) as String
			return path
		endfunction

		unsafe function __SetPath( readonly name as String )
			path = name
		endfunction

		' A destructor cannot throw, so closing that fails here stops the program.
		' close( ) first to catch it
		unsafe function ~File( )
			if not is_null( file ) then
				var code = finish( )
				if code <> 0 as Int32 then
					std.io.print_error( "Cannot close " + path + ": " + __TextAt( __StrError( code ) ) )
					precondition_violation( "file could not be closed" )
				endif
			endif
		endfunction

		unsafe function is_open( ) as Boolean
			return not is_null( file )
		endfunction

		' Closes the file now, rather than when it ends.  It is closed even when
		' this throws
		unsafe function close( )
			if is_null( file ) then
				precondition_violation( "file is closed" )
			endif
			var code = finish( )
			if code <> 0 as Int32 then
				__FileFailedCode( std.fs.FileSystemOperation.close, path, code )
			endif
		endfunction

		private unsafe function descriptor( ) as Int32
			return ( std.sys.address( file ) - 1 ) as Int32
		endfunction

		' Writes what is pending and closes the descriptor, which is done even when
		' writing fails.  Gives 0, or the errno of what failed first
		private unsafe function finish( ) as Int32
			var code = write_pending( )
			var fd = descriptor( )
			_ = take( file )
			used = 0
			' Not tried again when it fails, as the number may be another file's
			if __CloseFile( fd ) <> 0 as Int32 and code = 0 as Int32 then
				code = __Errno( )
			endif
			return code
		endfunction

		' What could not be written stays pending.  Gives 0, or the errno
		private unsafe function write_pending( ) as Int32
			if used = 0 then
				return 0 as Int32
			endif
			var done = 0
			var code = __WriteFrom( descriptor( ), std.sys.handle_of( pending ), used, done )
			if done > 0 and done < used then
				pending.remove( 0, done )
				pending.resize( 65536 )
			endif
			used = used - done
			return code
		endfunction

		private unsafe function write_out( )
			var code = write_pending( )
			if code <> 0 as Int32 then
				__FileFailedCode( std.fs.FileSystemOperation.write, path, code )
			endif
		endfunction

		' Adds count units from memory to what is written
		private unsafe function put( from as Handle, count as Int64 )
			' Writing starts where reading got to, not where the buffer was filled
			' to.  What cannot be sought, such as a pipe, keeps what it has read
			drop_input( )

			if used + count > 65536 then
				write_out( )
			endif
			if count >= 65536 then
				var done = 0
				var code = __WriteFrom( descriptor( ), from, count, done )
				if code <> 0 as Int32 then
					__FileFailedCode( std.fs.FileSystemOperation.write, path, code )
				endif
				return
			endif
			if pending.is_empty( ) then
				pending.resize( 65536 )
			endif
			_ = __CopyUnits( std.sys.offset( std.sys.handle_of( pending ), used ), from, count as UInt64 )
			used = used + count
			if terminal then
				foreach unit in std.sys.view( Char8, from, count )
					if unit = 10 as Char8 then
						write_out( )
						break
					endif
				next
			endif
		endfunction

		private unsafe function check_open( )
			if is_null( file ) then
				precondition_violation( "file is closed" )
			endif
		endfunction

		private unsafe function fail( operation as std.fs.FileSystemOperation )
			__FileFailed( operation, path )
		endfunction

		' What has no position cannot do what needs one
		private unsafe function check_seekable( operation as std.fs.FileSystemOperation )
			check_open( )
			if not seekable then
				' ESPIPE
				__FileFailedCode( operation, path, 29 as Int32 )
			endif
		endfunction

		' Puts the system where reading got to, and forgets what was read ahead.
		' What cannot be sought, such as a pipe, keeps what it has read
		private unsafe function drop_input( )
			if given < buffer.size( ) then
				if not seekable then
					ended = false
					return
				endif
				if __SeekFile( descriptor( ), given - buffer.size( ), 1 as Int32 ) < 0 then
					fail( std.fs.FileSystemOperation.seek )
				endif
			endif
			buffer.clear( )
			given = 0
			ended = false
		endfunction

		' Up to buffer.size( ) bytes, without waiting for all of them, into the
		' start of buffer.  Gives how many, which is 0 at the end
		unsafe function read_some( bytes as Byte[] mutable ) as Int64
			check_open( )
			write_out( )
			if bytes.is_empty( ) then
				return 0
			endif
			var unread = buffer.size( ) - given
			if unread > 0 then
				var count = bytes.size( )
				if unread < count then
					count = unread
				endif
				for n = 0 to count
					bytes[n] = buffer[given + n] as UInt8 as Byte
				next
				given = given + count
				return count
			endif
			var count = 0
			loop
				count = __ReadBytes( descriptor( ), bytes )
				if count >= 0 then
					break
				endif
				var code = __Errno( )
				' EINTR
				if code <> 4 as Int32 then
					__FileFailedCode( std.fs.FileSystemOperation.read, path, code )
				endif
			endloop
			return count
		endfunction

		' Writes the start of bytes, and gives how much of it was position, which can
		' be less than all.  write and write_bytes write all
		unsafe function write_some( readonly bytes as Byte[] ) as Int64
			check_open( )
			write_out( )
			drop_input( )
			if bytes.is_empty( ) then
				return 0
			endif
			var count = 0
			loop
				count = __WriteBytes( descriptor( ), bytes )
				if count >= 0 then
					break
				endif
				var code = __Errno( )
				if code <> 4 as Int32 then
					__FileFailedCode( std.fs.FileSystemOperation.write, path, code )
				endif
			endloop
			return count
		endfunction

		' read_some from offset, without changing the position
		unsafe function read_some_at( offset as Int64, bytes as Byte[] mutable ) as Int64
			pre( offset >= 0, "offset is negative" )
			check_seekable( std.fs.FileSystemOperation.read )
			check_positional( std.fs.FileSystemOperation.read )
			write_out( )
			if bytes.is_empty( ) then
				return 0
			endif
			var count = 0
			loop
				count = __ReadBytesAt( descriptor( ), bytes, offset )
				if count >= 0 then
					break
				endif
				var code = __Errno( )
				if code <> 4 as Int32 then
					__FileFailedCode( std.fs.FileSystemOperation.read, path, code )
				endif
			endloop
			return count
		endfunction

		' write_some at offset, without changing the position.  A file opened to
		' append cannot, as Linux would write at its end
		unsafe function write_some_at( offset as Int64, readonly bytes as Byte[] ) as Int64
			pre( offset >= 0, "offset is negative" )
			check_seekable( std.fs.FileSystemOperation.write )
			check_positional( std.fs.FileSystemOperation.write )
			if appending then
				throw std.fs.FileSystemError( std.fs.FileSystemErrorKind.unsupported_operation, std.fs.FileSystemOperation.write, path, 0 as UInt64, std.fs.ErrorDomain.errno, "Cannot write " + path + ": a file opened to append cannot write at an offset" )
			endif
			write_out( )
			' What was read ahead can be what this changes
			drop_input( )
			if bytes.is_empty( ) then
				return 0
			endif
			var count = 0
			loop
				count = __WriteBytesAt( descriptor( ), bytes, offset )
				if count >= 0 then
					break
				endif
				var code = __Errno( )
				if code <> 4 as Int32 then
					__FileFailedCode( std.fs.FileSystemOperation.write, path, code )
				endif
			endloop
			return count
		endfunction

		private unsafe function check_positional( operation as std.fs.FileSystemOperation )
			when std.target.os = "windows" then
				throw std.fs.FileSystemError( std.fs.FileSystemErrorKind.unsupported_operation, operation, path, 0 as UInt64, std.fs.ErrorDomain.errno, std.fs.__FailedText( operation ) + path + ": not supported on Windows yet" )
			endwhen
		endfunction

		' Where the next sequential read or write is, from the start.  What is
		' appended is written first, to learn where it went
		unsafe function position( ) as Int64
			check_seekable( std.fs.FileSystemOperation.seek )
			if appending then
				write_out( )
			endif
			var at = __SeekFile( descriptor( ), 0, 1 as Int32 )
			if at < 0 then
				fail( std.fs.FileSystemOperation.seek )
			endif
			return at - ( buffer.size( ) - given ) + used
		endfunction

		' Moves to offset from the origin, and gives the position then.  One past
		' the end is allowed.  Every write of a file opened to append still goes at
		' its end
		unsafe function seek( offset as Int64, origin as std.io.SeekOrigin ) as Int64
			check_seekable( std.fs.FileSystemOperation.seek )
			write_out( )
			var target = offset
			var whence = 0 as Int32
			switch origin
			case std.io.SeekOrigin.start
				whence = 0 as Int32
			case std.io.SeekOrigin.current
				target = position( ) + offset
			case std.io.SeekOrigin.end
				whence = 2 as Int32
			endswitch
			var at = __SeekFile( descriptor( ), target, whence )
			if at < 0 then
				fail( std.fs.FileSystemOperation.seek )
			endif
			buffer.clear( )
			given = 0
			ended = false
			return at
		endfunction

		' How many bytes the file has, after what was written
		unsafe function size( ) as Int64
			check_seekable( std.fs.FileSystemOperation.seek )
			write_out( )
			var fd = descriptor( )
			var at = __SeekFile( fd, 0, 1 as Int32 )
			var result = __SeekFile( fd, 0, 2 as Int32 )
			if at < 0 or result < 0 or __SeekFile( fd, at, 0 as Int32 ) < 0 then
				fail( std.fs.FileSystemOperation.seek )
			endif
			return result
		endfunction

		' Makes the file that long.  What it gains reads as 0s.  The position does
		' not change, even when it is then past the end
		unsafe function resize( size as Int64 )
			pre( size >= 0, "size is negative" )
			check_seekable( std.fs.FileSystemOperation.resize )
			write_out( )
			drop_input( )
			var code = __ResizeFile( descriptor( ), size )
			if code <> 0 as Int32 then
				__FileFailedCode( std.fs.FileSystemOperation.resize, path, code )
			endif
		endfunction

		' Returns when what was written is on the device
		unsafe function sync( )
			sync_file( false )
		endfunction

		' The same, without what is not needed to read the data back, such as
		' the time it was changed
		unsafe function sync_data( )
			sync_file( true )
		endfunction

		private unsafe function sync_file( data_only as Boolean )
			check_open( )
			write_out( )
			var code = __SyncFile( descriptor( ), data_only )
			if code <> 0 as Int32 then
				__FileFailedCode( std.fs.FileSystemOperation.sync, path, code )
			endif
		endfunction

		' Reads more of the file into the buffer.  Gives false at the end
		private unsafe function fill( ) as Boolean
			if is_null( file ) then
				precondition_violation( "file is closed" )
			endif
			' What was written is there to be read
			write_out( )
			if ended then
				return false
			endif
			if given > 0 then
				buffer.remove( 0, given )
				given = 0
			endif
			var chunk as Char8[]
			chunk.resize( 65536 )
			var count = 0
			loop
				count = __ReadUnits( descriptor( ), chunk, 65536 )
				if count >= 0 then
					break
				endif
				var code = __Errno( )
				' EINTR
				if code <> 4 as Int32 then
					__FileFailedCode( std.fs.FileSystemOperation.read, path, code )
				endif
			endloop
			if count = 0 then
				ended = true
			endif
			chunk.resize( count )
			buffer.append_all( chunk )
			return count > 0
		endfunction

		' true when everything has been read
		unsafe function at_end( ) as Boolean
			while given = buffer.size( )
				if not fill( ) then
					return true
				endif
			wend
			return false
		endfunction

		' The next line, without its "\n" or "\r\n".  At the end it is empty, so use
		' at_end( ) to tell the end from an empty line.  Units that are not valid
		' UTF-8 become U+FFFD
		unsafe function read_line( ) as String
			var searched = given
			loop
				while searched < buffer.size( )
					if buffer[searched] = 10 as Char8 then
						var stop = searched
						if stop > given and buffer[stop - 1] = 13 as Char8 then
							stop = stop - 1
						endif
						var line = buffer.slice( given, stop - given )
						given = searched + 1
						return __DecodeLossy( line )
					endif
					searched = searched + 1
				wend
				var done = given
				if not fill( ) then
					' The last line, which has no "\n"
					var line = buffer.slice( given, buffer.size( ) - given )
					given = buffer.size( )
					return __DecodeLossy( line )
				endif
				' Fill moved what was left to the start
				searched = searched - done
			endloop
		endfunction

		' The rest of the file as text.  Units that are not valid UTF-8 become
		' U+FFFD
		unsafe function read_text( ) as String
			return __DecodeLossy( rest_of( ) )
		endfunction

		' The rest of the file, exactly as it is
		unsafe function read_bytes( ) as Byte[]
			return __AsBytes( rest_of( ) )
		endfunction

		' Up to count more bytes of the file.  Fewer at the end
		unsafe function read_bytes( count as Int64 ) as Byte[]
			while buffer.size( ) - given < count
				if not fill( ) then
					break
				endif
			wend
			var available = buffer.size( ) - given
			var size = count
			if available < size then
				size = available
			endif
			var units = buffer.slice( given, size )
			given = given + size
			return __AsBytes( units )
		endfunction

		private unsafe function rest_of( ) as Char8[]
			while fill( )
			wend
			var units = buffer.slice( given, buffer.size( ) - given )
			given = buffer.size( )
			return units
		endfunction

		unsafe function write( readonly text as String )
			if is_null( file ) then
				precondition_violation( "file is closed" )
			endif
			var count = text.__UnitCount( )
			if count > 0 then
				put( text.__FirstUnit( ), count )
			endif
		endfunction

		' Writes text and a new line
		unsafe function write_line( readonly text as String )
			write( text )
			write( "\n" )
		endfunction

		' Writes the text of a value, as std.io.print does, but to the file, which
		' keeps it in its buffer
		function print( readonly value )
			write( std.__Text( value ) )
		endfunction

		' Writes std.format( format, ... )
		function print( format as String const, readonly first, readonly ...rest )
			write( std.__Format( "std.io.File.print", format, first, ...rest ) )
		endfunction

		' The same, followed by a new line
		function println( readonly value )
			write_line( std.__Text( value ) )
		endfunction

		function println( format as String const, readonly first, readonly ...rest )
			write_line( std.__Format( "std.io.File.println", format, first, ...rest ) )
		endfunction

		' A new line
		function println( )
			write( "\n" )
		endfunction

		' Writes the texts of args with sep between them, as std.io.dump does
		function dump( sep as String const, readonly ...args )
			write( std.__Joined( sep, ...args ) )
		endfunction

		' The same, followed by a new line
		function dumpln( sep as String const, readonly ...args )
			write_line( std.__Joined( sep, ...args ) )
		endfunction

		unsafe function write_bytes( readonly bytes as Byte[] )
			if is_null( file ) then
				precondition_violation( "file is closed" )
			endif
			if bytes.size( ) > 0 then
				put( std.sys.handle_of( bytes ), bytes.size( ) )
			endif
		endfunction

		' Writes the bytes of a view, which std.Sink uses
		unsafe function write( readonly bytes as View( of Byte[] ) )
			if bytes.size( ) > 0 then
				write_bytes( std.sys.view( Byte, bytes.__Data( ), bytes.size( ) ) )
			endif
		endfunction

		' Writes what the file keeps in its buffer now, rather than later
		unsafe function flush( )
			if is_null( file ) then
				' EBADF
				__FileFailedCode( std.fs.FileSystemOperation.write, path, 9 as Int32 )
			endif
			write_out( )
		endfunction
	endclass

	' A file whose bytes are read where the system has them, without copying them
	' into the program first.  It can be moved but not copied, and gives the
	' memory back when it ends.  Nothing checks that other programs do not change
	' the file, or make it shorter, while it is mapped
	class MappedFile
		private var map as __MemoryMap
		private var opened = false

		' A file that is not open, such as what take( ) leaves
		function MappedFile( )
		endfunction

		unsafe function MappedFile( readonly path as CStringView )
			pre( not path.is_null( ), "file path cannot be null" )
			map = __MemoryMap( path )
			opened = true
		endfunction

		unsafe function is_open( ) as Boolean
			return opened
		endfunction

		' Gives the memory back now, rather than when it ends
		unsafe function close( )
			check_open( )
			opened = false
			' What is taken ends here
			_ = take( map )
		endfunction

		' How many bytes it has
		function size( ) as Int64
			check_open( )
			return map.size( )
		endfunction

		' Calls work with the bytes, which are not copied as those of
		' read_bytes( ) are
		unsafe function read( of F )( work as F )
			check_open( )
			return work( std.sys.view( Byte, map.data( ), map.size( ) ) )
		endfunction

		' The same, with the bytes as Char8s.  They may not be valid UTF-8
		unsafe function read_units( of F )( work as F )
			check_open( )
			return work( std.sys.view( Char8, map.data( ), map.size( ) ) )
		endfunction

		' The same, with a View of the bytes, which std.Source uses
		unsafe function __ReadView( of F )( work as F )
			check_open( )
			return work( std.sys.readonly_view( Byte, map.data( ), map.size( ) ) )
		endfunction

		private unsafe function check_open( )
			if not opened then
				precondition_violation( "file is closed" )
			endif
		endfunction
	endclass

	' Standard output or standard error, with the functions of a File that write.
	' It is written directly, not kept in a buffer, so it is in order with what
	' std.io.print writes and is not lost if the program ends abruptly.  Use
	' std.io.out and std.io.error
	class StandardStream
		private var number as Int32

		' Standard output
		function StandardStream( )
			number = 1 as Int32
		endfunction

		' number is 1 for standard output and 2 for standard error
		function StandardStream( number as Int32 )
			if number <> 1 as Int32 and number <> 2 as Int32 then
				precondition_violation( "number is not 1 or 2" )
			endif
			self.number = number
		endfunction

		private unsafe function failed( )
			if number = 1 as Int32 then
				__FileFailed( std.fs.FileSystemOperation.write, "standard output" )
			endif
			__FileFailed( std.fs.FileSystemOperation.write, "standard error" )
		endfunction

		function write( readonly text as String )
			if not text.__Write( number ) then
				failed( )
			endif
		endfunction

		' Writes the bytes of a view, which std.Sink uses.  They are written as
		' they are, so they need not be text
		unsafe function write( readonly bytes as View( of Byte[] ) )
			var from = bytes.__Data( )
			var left = bytes.size( )
			while left > 0
				var written = __WriteFile( number, std.sys.view( Byte, from, left ), left as UInt64 )
				if written <= 0 then
					failed( )
				endif
				from = std.sys.offset( from, written )
				left = left - written
			wend
		endfunction

		' Writes text and a new line
		function write_line( readonly text as String )
			if not text.__WriteLine( number ) then
				failed( )
			endif
		endfunction

		' Writes the text of a value
		function print( readonly value )
			write( std.__Text( value ) )
		endfunction

		' Writes std.format( format, ... )
		function print( format as String const, readonly first, readonly ...rest )
			write( std.__Format( "std.io.StandardStream.print", format, first, ...rest ) )
		endfunction

		' The same, followed by a new line
		function println( readonly value )
			write_line( std.__Text( value ) )
		endfunction

		function println( format as String const, readonly first, readonly ...rest )
			write_line( std.__Format( "std.io.StandardStream.println", format, first, ...rest ) )
		endfunction

		' A new line
		function println( )
			write_line( "" )
		endfunction

		' Writes the texts of args with sep between them, as std.io.dump does
		function dump( sep as String const, readonly ...args )
			write( std.__Joined( sep, ...args ) )
		endfunction

		' The same, followed by a new line
		function dumpln( sep as String const, readonly ...args )
			write_line( std.__Joined( sep, ...args ) )
		endfunction

		' Writes the bytes exactly as they are
		unsafe function write_bytes( readonly bytes as Byte[] )
			if bytes.size( ) = 0 then
				return
			endif
			var written = __WriteFile( number, bytes, bytes.size( ) as UInt64 )
			if written < 1 then
				failed( )
			endif
			' A pipe or a terminal can take less than it was given
			while written < bytes.size( )
				var rest = bytes.slice( written, bytes.size( ) - written )
				var more = __WriteFile( number, rest, rest.size( ) as UInt64 )
				if more < 1 then
					failed( )
				endif
				written = written + more
			wend
		endfunction

		' Does nothing, as nothing is kept in a buffer.  It is here so that code for
		' a File works with this too
		function flush( )
		endfunction
	endclass

	const out = std.io.StandardStream( 1 )
	const error = std.io.StandardStream( 2 )

	' Opens a file to read it from the start
	function open_read( readonly path as CStringView ) as std.io.File
		pre( not path.is_null( ), "file path cannot be null" )
		var f = std.io.File( path, "rb" )
		return f
	endfunction

	' Opens a file to write, which makes it empty, or makes it if there is none
	function open_write( readonly path as CStringView ) as std.io.File
		pre( not path.is_null( ), "file path cannot be null" )
		var f = std.io.File( path, "wb" )
		return f
	endfunction

	' Opens a file to write at its end, or makes it if there is none
	function open_append( readonly path as CStringView ) as std.io.File
		pre( not path.is_null( ), "file path cannot be null" )
		var f = std.io.File( path, "ab" )
		return f
	endfunction

	' The whole of a file as text.  Units that are not valid UTF-8 become U+FFFD
	function read_text( readonly path as CStringView ) as String
		pre( not path.is_null( ), "file path cannot be null" )
		var f = std.io.open_read( path )
		return f.read_text( )
	endfunction

	' The whole of a file, exactly as it is
	function read_bytes( readonly path as CStringView ) as Byte[]
		pre( not path.is_null( ), "file path cannot be null" )
		var f = std.io.open_read( path )
		return f.read_bytes( )
	endfunction

	' Makes the file hold just text
	function write_text( readonly path as CStringView, readonly text as String )
		pre( not path.is_null( ), "file path cannot be null" )
		var f = std.io.open_write( path )
		f.write( text )
		f.close( )
	endfunction

	' Makes the file hold just bytes
	function write_bytes( readonly path as CStringView, readonly bytes as Byte[] )
		pre( not path.is_null( ), "file path cannot be null" )
		var f = std.io.open_write( path )
		f.write_bytes( bytes )
		f.close( )
	endfunction

	' Adds text to the end of the file
	function append_text( readonly path as CStringView, readonly text as String )
		pre( not path.is_null( ), "file path cannot be null" )
		var f = std.io.open_append( path )
		f.write( text )
		f.close( )
	endfunction

	' true when the file exists and can be read
	unsafe function file_exists( readonly path as CStringView ) as Boolean
		pre( not path.is_null( ), "file path cannot be null" )
		var fd = __OpenFile( path, __OpenFlags( "rb" ) )
		if fd < 0 as Int32 then
			return false
		endif
		_ = __CloseFile( fd )
		return true
	endfunction

	unsafe function delete_file( readonly path as CStringView )
		pre( not path.is_null( ), "file path cannot be null" )
		if __Remove( path ) <> 0 then
			__FileFailed( std.fs.FileSystemOperation.remove, path.to_string_lossy( ) )
		endif
	endfunction

	' The next line of standard input, without its "\n" or "\r\n".  At the end it
	' is empty.  It reads one unit at a time, so it never reads past the line, and
	' other programs can read the rest
	unsafe function read_line( ) as String
		var line as Char8[]
		var unit as Char8[]
		unit.resize( 1 )
		while __ReadStandardInput( 0, unit, 1 ) = 1
			if unit[0] = 10 as Char8 then
				break
			endif
			line.append( unit[0] )
		wend
		if line.size( ) > 0 and line[line.size( ) - 1] = 13 as Char8 then
			line.pop( )
		endif
		return __DecodeLossy( line )
	endfunction
endnamespace

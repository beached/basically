' ----------------------------------------------------------------------------
' Files
' ----------------------------------------------------------------------------
' Built on C's FILE *.  A failure, such as a file that does not exist or a full
' disk, throws an ErrorType with C's errno as its code, and why as its message

declare function __FOpen lib "c" alias "fopen" ( path as std.CStringView, mode as std.CString ) as Handle
declare function __FClose lib "c" alias "fclose" ( file as Handle ) as Int32
declare function __FFlush lib "c" alias "fflush" ( file as Handle ) as Int32
declare function __FError lib "c" alias "ferror" ( file as Handle ) as Int32
declare function __FReadUnits lib "c" alias "fread" ( units as Char8[] mutable, size as UInt64, count as UInt64, file as Handle ) as UInt64
declare function __FWriteUnits lib "c" alias "fwrite" ( units as Char8[], size as UInt64, count as UInt64, file as Handle ) as UInt64
declare function __FWriteBytes lib "c" alias "fwrite" ( bytes as Byte[], size as UInt64, count as UInt64, file as Handle ) as UInt64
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

' Throws an ErrorType for what failed on path with the given C errno code
unsafe function __FileFailedCode( readonly what as String, readonly path as String, code as Int32 )
	var reason = __StrError( code )
	var units as Char8[]
	std.copy_from_handle( reason, __StrLen( reason ) as Int64, units )
	throw std.ErrorType( what + " " + path + ": " + __DecodeLossy( units ), code )
endfunction

' Throws an ErrorType for what failed on path, with C's errno and reason.
' errno is read first, as other calls can change it
unsafe function __FileFailed( readonly what as String, readonly path as String )
	__FileFailedCode( what, path, __Errno( ) )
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
				throw std.ErrorType( "Cannot map " + path.to_string_lossy( ) + ": " + std.platform.windows.error_text( code ), code )
			endif
		else
			var code = std.platform.posix.map_file( path, memory, count )
			if code <> 0 as Int32 then
				throw std.ErrorType( "Cannot map " + path.to_string_lossy( ) + ": " + std.platform.posix.error_text( code ), code )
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
	class File
		private var file as Handle
		private var path as String
		' What has been read from the file but not given yet, from position on
		private var buffer as Char8[]
		private var position = 0
		private var ended = false

		' A file that is not open, such as what take( ) leaves
		function File( )
		endfunction

		unsafe function File( readonly path as CStringView, readonly mode as String )
			pre( not path.is_null( ), "file path cannot be null" )
			self.path = path.to_string_lossy( )
			' A program that this one runs does not get the file
			var full = mode
			when std.target.os <> "windows" then
				full.append( "e" )
			endwhen
			file = __FOpen( path, full )
			if is_null( file ) then
				__FileFailed( "Cannot open", self.path )
			endif
		endfunction

		' A destructor cannot throw, so closing that fails here stops the program.
		' close( ) first to catch it
		unsafe function ~File( )
			if not is_null( file ) then
				if __FClose( file ) <> 0 then
					__PError( "Cannot close " + path )
					precondition_violation( "file could not be closed" )
				endif
			endif
		endfunction

		unsafe function is_open( ) as Boolean
			return not is_null( file )
		endfunction

		' Closes the file now, rather than when it ends
		unsafe function close( )
			var h = take( file )
			if is_null( h ) then
				precondition_violation( "file is closed" )
			endif
			if __FClose( h ) <> 0 then
				__FileFailed( "Cannot close", path )
			endif
		endfunction

		' Reads more of the file into the buffer.  Gives false at the end
		private unsafe function fill( ) as Boolean
			if is_null( file ) then
				precondition_violation( "file is closed" )
			endif
			if ended then
				return false
			endif
			if position > 0 then
				buffer.remove( 0, position )
				position = 0
			endif
			var chunk as Char8[]
			chunk.resize( 65536 )
			var count = __FReadUnits( chunk, 1, 65536, file ) as Int64
			if count < 65536 then
				if __FError( file ) <> 0 then
					__FileFailed( "Cannot read", path )
				endif
				ended = true
			endif
			chunk.resize( count )
			buffer.append_all( chunk )
			return count > 0
		endfunction

		' true when everything has been read
		unsafe function at_end( ) as Boolean
			while position = buffer.size( )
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
			var searched = position
			loop
				while searched < buffer.size( )
					if buffer[searched] = 10 as Char8 then
						var stop = searched
						if stop > position and buffer[stop - 1] = 13 as Char8 then
							stop = stop - 1
						endif
						var line = buffer.slice( position, stop - position )
						position = searched + 1
						return __DecodeLossy( line )
					endif
					searched = searched + 1
				wend
				var done = position
				if not fill( ) then
					' The last line, which has no "\n"
					var line = buffer.slice( position, buffer.size( ) - position )
					position = buffer.size( )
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
			while buffer.size( ) - position < count
				if not fill( ) then
					break
				endif
			wend
			var available = buffer.size( ) - position
			var size = count
			if available < size then
				size = available
			endif
			var units = buffer.slice( position, size )
			position = position + size
			return __AsBytes( units )
		endfunction

		private unsafe function rest_of( ) as Char8[]
			while fill( )
			wend
			var units = buffer.slice( position, buffer.size( ) - position )
			position = buffer.size( )
			return units
		endfunction

		unsafe function write( readonly text as String )
			if is_null( file ) then
				precondition_violation( "file is closed" )
			endif
			if not text.__WriteTo( file ) then
				__FileFailed( "Cannot write", path )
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
			if bytes.size( ) > 0 and __FWriteBytes( bytes, 1, bytes.size( ) as UInt64, file ) <> bytes.size( ) as UInt64 then
				__FileFailed( "Cannot write", path )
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
			if is_null( file ) or __FFlush( file ) <> 0 then
				__FileFailed( "Cannot write", path )
			endif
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
				__FileFailed( "Cannot write", "standard output" )
			endif
			__FileFailed( "Cannot write", "standard error" )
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
		var h = __FOpen( path, "rb" )
		if is_null( h ) then
			return false
		endif
		__FClose( h )
		return true
	endfunction

	unsafe function delete_file( readonly path as CStringView )
		pre( not path.is_null( ), "file path cannot be null" )
		if __Remove( path ) <> 0 then
			__FileFailed( "Cannot delete", path.to_string_lossy( ) )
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

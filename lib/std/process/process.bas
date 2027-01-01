' import std.process: other programs, started with arguments that are passed as
' they are, with no shell.  Linux and macOS

import std.binary
import std.signal
import std.task
import std.task_runtime
import std.time

' The descriptor that the reaper of detached processes reads, plus one, or 0
declare function __ProcessReaperWord intrinsic "global_slot" ( ) as Handle

' Held while an inherited pipe end is claimed
declare function __InheritedLock intrinsic "global_slot" ( ) as Handle

namespace std.platform.posix
	' A posix_spawn_file_actions_t and a posix_spawnattr_t are passed as memory
	' of 512 bytes, which is more than either takes
	declare function posix_spawn lib "c" ( pid as Int32 mutable, path as std.CString, actions as Handle, attributes as Handle, arguments as Int64[], environment as Handle ) as Int32
	declare function posix_spawn_file_actions_init lib "c" ( actions as Handle ) as Int32
	declare function posix_spawn_file_actions_destroy lib "c" ( actions as Handle ) as Int32
	declare function posix_spawn_file_actions_adddup2 lib "c" ( actions as Handle, from as Int32, into as Int32 ) as Int32
	declare function posix_spawn_file_actions_addopen lib "c" ( actions as Handle, fd as Int32, path as std.CString, flags as Int32, mode as UInt32 ) as Int32
	declare function posix_spawn_file_actions_addchdir_np lib "c" ( actions as Handle, path as std.CString ) as Int32
	declare function posix_spawn_file_actions_addclose lib "c" ( actions as Handle, fd as Int32 ) as Int32
	' glibc 2.34
	declare function posix_spawn_file_actions_addclosefrom_np lib "c" ( actions as Handle, from as Int32 ) as Int32
	' macOS
	declare function posix_spawn_file_actions_addinherit_np lib "c" ( actions as Handle, fd as Int32 ) as Int32
	declare function posix_spawnattr_init lib "c" ( attributes as Handle ) as Int32
	declare function posix_spawnattr_destroy lib "c" ( attributes as Handle ) as Int32
	declare function posix_spawnattr_setflags lib "c" ( attributes as Handle, flags as Int16 ) as Int32
	declare function posix_spawnattr_setsigmask lib "c" ( attributes as Handle, mask as Handle ) as Int32
	declare function posix_spawnattr_setsigdefault lib "c" ( attributes as Handle, signals as Handle ) as Int32
	declare function waitpid lib "c" ( pid as Int32, status as Int32 mutable, options as Int32 ) as Int32
	declare function access lib "c" ( path as std.CString, mode as Int32 ) as Int32
	declare function strlen_of lib "c" alias "strlen" ( text as Handle ) as UInt64

	' struct kevent, of macOS
	class KernelEvent layout c
		var ident = 0 as UInt64
		var filter = 0 as Int16
		var flags = 0 as UInt16
		var fflags = 0 as UInt32
		var data = 0
		var user = 0
	endclass

	declare function kqueue lib "c" ( ) as Int32
	declare function kevent lib "c" ( queue as Int32, changes as KernelEvent[] mutable, change_count as Int32, events as Handle, event_count as Int32, time as Handle ) as Int32
	declare function environment_address lib "c" alias "_NSGetEnviron" ( ) as Handle
	' C's environ, which macOS gives through _NSGetEnviron instead
	declare var environ lib "c" as Handle
endnamespace

' The environment of this program, as C's array of "name=value"
unsafe function __Environment( ) as Handle
	when std.target.os = "macos" then
		var held as Handle[]
		std.copy_from_handle( std.platform.posix.environment_address( ), 1, held )
		return held[0]
	else
		return std.platform.posix.environ
	endwhen
endfunction

' A descriptor that becomes readable when the process ends, or -1 when there is
' none, and it has to be asked about now and then
unsafe function __ProcessDescriptor( pid as Int32 ) as Int32
	when std.target.os = "linux" and ( std.target.arch = "x86_64" or std.target.arch = "aarch64" or std.target.arch = "riscv64" ) then
		' pidfd_open, whose descriptor is close-on-exec.  Linux 5.3
		var fd = std.sys.syscall( 434, pid as Int64, 0 )
		if fd < 0 then
			return -1 as Int32
		endif
		return fd as Int32
	elsewhen std.target.os = "macos" then
		var queue = std.platform.posix.kqueue( )
		if queue < 0 as Int32 then
			return -1 as Int32
		endif
		_ = std.platform.posix.set_descriptor_option( queue, 2 as Int32, 1 as Int32 )
		var change = std.platform.posix.KernelEvent( )
		change.ident = pid as UInt64
		' EVFILT_PROC, EV_ADD and NOTE_EXIT
		change.filter = -5 as Int16
		change.flags = 1 as UInt16
		change.fflags = 2147483648 as UInt32
		var changes as std.platform.posix.KernelEvent[]
		changes.append( change )
		if std.platform.posix.kevent( queue, changes, 1 as Int32, __AddressHandle( 0 ), 0 as Int32, __AddressHandle( 0 ) ) < 0 as Int32 then
			_ = std.platform.posix.close( queue )
			return -1 as Int32
		endif
		return queue
	else
		return -1 as Int32
	endwhen
endfunction

' Collects the processes that were detached, so that none stays a zombie.  Each
' comes through its pipe as a process number and a descriptor, of 4 bytes each
unsafe function __ProcessReaper( argument as Handle ) as Handle
	var reader = std.sys.address( argument ) as Int32
	var processes as Int32[]
	var watches as Int32[]
	while true
		var fds as std.platform.posix.PollFd[]
		var first = std.platform.posix.PollFd( )
		first.fd = reader
		first.events = 1 as Int16
		fds.append( first )
		' Those with no descriptor are asked about now and then
		var milliseconds = -1 as Int32
		foreach watch in watches
			if watch < 0 as Int32 then
				milliseconds = 100 as Int32
			else
				var one = std.platform.posix.PollFd( )
				one.fd = watch
				one.events = 1 as Int16
				fds.append( one )
			endif
		next
		_ = std.platform.posix.poll( fds, fds.size( ) as UInt64, milliseconds )
		if fds[0].revents <> 0 as Int16 then
			var added as Int32[const 2]
			if std.platform.posix.read_memory( reader, std.sys.handle_to( added ), 8 as UInt64 ) = 8 then
				processes.append( added[0] )
				watches.append( added[1] )
			endif
		endif
		var n = 0
		while n < processes.size( )
			var status = 0 as Int32
			' WNOHANG
			if std.platform.posix.waitpid( processes[n], status, 1 as Int32 ) = 0 as Int32 then
				n = n + 1
			else
				if watches[n] >= 0 as Int32 then
					_ = std.platform.posix.close( watches[n] )
				endif
				processes.remove( n, 1 )
				watches.remove( n, 1 )
			endif
		wend
	wend
endfunction

' Gives a running process to the reaper, which is made the first time, and
' closes its descriptor.  Gives false when there can be no reaper
unsafe function __ReapLater( pid as Int32, watch as Int32 ) as Boolean
	when std.target.os = "windows" then
		return false
	else
		var word = __ProcessReaperWord( )
		var writer = __AtomicLoadAt( Int64, word, __LoadOrder.acquire )
		if writer = 0 then
			var ends_reader = 0 as Int32
			var ends_writer = 0 as Int32
			if __OpenPipe( ends_reader, ends_writer ) <> 0 as Int32 then
				return false
			endif
			if __AtomicCompareExchangeAt( word, writer, ( ends_writer as Int64 ) + 1, __MemoryOrder.acq_rel, __LoadOrder.acquire ) then
				var thread = __AddressHandle( 0 )
				if std.platform.posix.pthread_create( thread, __AddressHandle( 0 ), __ProcessReaper, __AddressHandle( ends_reader as Int64 ) ) <> 0 as Int32 then
					return false
				endif
				_ = std.platform.posix.pthread_detach( thread )
				writer = ( ends_writer as Int64 ) + 1
			else
				_ = std.platform.posix.close( ends_reader )
				_ = std.platform.posix.close( ends_writer )
				writer = __AtomicLoadAt( Int64, word, __LoadOrder.acquire )
			endif
		endif
		var added as Int32[const 2]
		added[0] = pid
		added[1] = watch
		' A write this small is not split
		return std.platform.posix.write_memory( ( writer - 1 ) as Int32, std.sys.handle_of( added ), 8 as UInt64 ) = 8
	endwhen
endfunction

' What each message of PipeWriter.send begins with
const __MessageMark = 7165064745023009121u

namespace std.process
	' A program could not be started, or the system would not do what was asked
	' of one.  code is C's errno, or 0
	class ProcessError
		var code = 0 as Int32
		private var text = ""

		function ProcessError( )
		endfunction

		function ProcessError( readonly text as String )
			self.text = text
		endfunction

		function ProcessError( readonly text as String, code as Int32 )
			self.text = text
			self.code = code
		endfunction

		function message( ) as String
			return text
		endfunction
	endclass

	' The end of a pipe that is read.  It can be moved but not copied, e.g. into a
	' task.  A read waits for what it needs, and throws std.task.CancelledError
	' when the task or the token is cancelled.  What has arrived then stays for
	' the next read
	class PipeReader
		' The descriptor plus one, or null when it is closed
		private var handle as Handle
		' What was received and not given yet, from position on
		private var buffer as Char8[]
		private var position = 0
		private var ended = false
		' The largest message that receive takes
		private var message_limit = 16777216

		' Closed
		function PipeReader( )
		endfunction

		' Takes a descriptor that does not block, for std.process.__Reader
		unsafe function __Open( fd as Int32 )
			close( )
			handle = __AddressHandle( ( fd as Int64 ) + 1 )
		endfunction

		unsafe function ~PipeReader( )
			close( )
		endfunction

		unsafe function is_open( ) as Boolean
			return not is_null( handle )
		endfunction

		' Closing again does nothing
		unsafe function close( )
			when std.target.os <> "windows" then
				var held = take( handle )
				if not is_null( held ) then
					_ = std.platform.posix.close( ( std.sys.address( held ) - 1 ) as Int32 )
				endif
			endwhen
			buffer = Char8[0]
			position = 0
		endfunction

		unsafe function __Descriptor( ) as Int32
			if is_null( handle ) then
				precondition_violation( "pipe is closed" )
			endif
			return ( std.sys.address( handle ) - 1 ) as Int32
		endfunction

		' Receives more.  Gives false at the end
		private unsafe function fill( token as Handle ) as Boolean
			var fd = __Descriptor( )
			if ended then
				return false
			endif
			if position > 0 then
				buffer.remove( 0, position )
				position = 0
			endif
			var held = buffer.size( )
			buffer.resize( held + 65536 )
			var count = 0
			var code = 0 as Int32
			var status = __ReadDescriptor( fd, std.sys.offset( std.sys.handle_of( buffer ), held ), 65536, token, __Never, count, code )
			buffer.resize( held + count )
			if status = __DescriptorFailed then
				throw std.process.ProcessError( "Cannot read the pipe: " + std.platform.posix.error_text( code ), code )
			elseif status <> __DescriptorReady then
				throw std.task.CancelledError( )
			endif
			ended = count = 0
			return count > 0
		endfunction

		private unsafe function give( size as Int64 ) as Char8[]
			var units = buffer.slice( position, size )
			position = position + size
			return units
		endfunction

		private unsafe function ends_at( token as Handle ) as Boolean
			while position = buffer.size( )
				if not fill( token ) then
					return true
				endif
			wend
			return false
		endfunction

		private unsafe function line( token as Handle ) as String
			var searched = position
			loop
				while searched < buffer.size( )
					if buffer[searched] = 10 as Char8 then
						var stop = searched
						if stop > position and buffer[stop - 1] = 13 as Char8 then
							stop = stop - 1
						endif
						var found = buffer.slice( position, stop - position )
						position = searched + 1
						return __DecodeLossy( found )
					endif
					searched = searched + 1
				wend
				var done = position
				if not fill( token ) then
					return __DecodeLossy( give( buffer.size( ) - position ) )
				endif
				' Fill moved what was left to the start
				searched = searched - done
			endloop
		endfunction

		private unsafe function rest( token as Handle ) as Char8[]
			while fill( token )
			wend
			return give( buffer.size( ) - position )
		endfunction

		private unsafe function up_to( count as Int64, token as Handle ) as Byte[]
			while buffer.size( ) - position < count
				if not fill( token ) then
					break
				endif
			wend
			var size = buffer.size( ) - position
			if count < size then
				size = count
			endif
			return __AsBytes( give( size ) )
		endfunction

		private unsafe function arrived( count as Int64, token as Handle ) as Byte[]
			if count > 0 then
				_ = ends_at( token )
			endif
			var size = buffer.size( ) - position
			if count < size then
				size = count
			endif
			return __AsBytes( give( size ) )
		endfunction

		private unsafe function exactly( count as Int64, token as Handle ) as Byte[]
			while buffer.size( ) - position < count
				if not fill( token ) then
					throw std.process.ProcessError( "The pipe ended before all of the bytes" )
				endif
			wend
			return __AsBytes( give( count ) )
		endfunction

		' Waits until count bytes are here.  Gives false when the end comes first
		private unsafe function holds( count as Int64, token as Handle ) as Boolean
			while buffer.size( ) - position < count
				if not fill( token ) then
					return false
				endif
			wend
			return true
		endfunction

		' Closes, as where the next message starts is not known, and gives the
		' error to throw
		private unsafe function refused( readonly text as String ) as std.binary.DecodeError
			close( )
			return std.binary.DecodeError( text )
		endfunction

		private unsafe function number_at( offset as Int64 ) as UInt64
			return std.binary.decode( UInt64, __AsBytes( buffer.slice( position + offset, 8 ) ) )
		endfunction

		private unsafe function take_message( T as Type const, token as Handle ) as Optional( of T )
			const kind = std.binary.__TypeId( T )
			if not holds( 1, token ) then
				return Optional( of T )( )
			endif
			' Nothing is taken until all of it is here, so a cancelled receive can
			' be made again
			if not holds( 24, token ) then
				throw refused( "the pipe ended inside a message" )
			endif
			if number_at( 0 ) <> __MessageMark then
				throw refused( "what is in the pipe is not a message" )
			endif
			if number_at( 8 ) <> kind then
				throw refused( "the message is not a " + std.refl.typename( T ) )
			endif
			var length = number_at( 16 )
			if length > message_limit as UInt64 then
				throw refused( "the message is over the limit" )
			endif
			var size = length as Int64
			if not holds( 24 + size, token ) then
				throw refused( "the pipe ended inside a message" )
			endif
			var payload = __AsBytes( buffer.slice( position + 24, size ) )
			position = position + 24 + size
			var limits as std.binary.Limits
			limits.max_bytes = message_limit
			var result = Optional( of T )( )
			try
				result = Optional( of T )( std.binary.decode( T, payload, limits ) )
			catch( error as std.binary.DecodeError )
				close( )
				throw error
			endtry
			return result
		endfunction

		' The largest message in bytes that receive takes, 16 MiB unless set
		function set_message_limit( bytes as Int64 )
			pre( bytes > 0 )
			message_limit = bytes
		endfunction

		' The next message that a PipeWriter sent as a T, or nothing at the end.
		' Bytes that are not one throw std.binary.DecodeError, and close this
		unsafe function receive( T as Type const ) as Optional( of T )
			return take_message( T, __AddressHandle( 0 ) )
		endfunction

		unsafe function receive( T as Type const, readonly token as std.task.Token ) as Optional( of T )
			return take_message( T, token.__State( ) )
		endfunction

		' Whether nothing more will come.  Waits for data or the end
		unsafe function at_end( ) as Boolean
			return ends_at( __AddressHandle( 0 ) )
		endfunction

		unsafe function at_end( readonly token as std.task.Token ) as Boolean
			return ends_at( token.__State( ) )
		endfunction

		' The next line, without its "\n" or "\r\n".  At the end it is empty
		unsafe function read_line( ) as String
			return line( __AddressHandle( 0 ) )
		endfunction

		unsafe function read_line( readonly token as std.task.Token ) as String
			return line( token.__State( ) )
		endfunction

		' Everything left, as text
		unsafe function read_text( ) as String
			return __DecodeLossy( rest( __AddressHandle( 0 ) ) )
		endfunction

		unsafe function read_text( readonly token as std.task.Token ) as String
			return __DecodeLossy( rest( token.__State( ) ) )
		endfunction

		' Everything left
		unsafe function read_bytes( ) as Byte[]
			return __AsBytes( rest( __AddressHandle( 0 ) ) )
		endfunction

		unsafe function read_bytes( readonly token as std.task.Token ) as Byte[]
			return __AsBytes( rest( token.__State( ) ) )
		endfunction

		' count bytes, fewer only at the end
		unsafe function read_bytes( count as Int64 ) as Byte[]
			pre( count >= 0 )
			return up_to( count, __AddressHandle( 0 ) )
		endfunction

		unsafe function read_bytes( count as Int64, readonly token as std.task.Token ) as Byte[]
			pre( count >= 0 )
			return up_to( count, token.__State( ) )
		endfunction

		' Up to count bytes, as soon as there are any.  Empty only at the end
		unsafe function read_some( count as Int64 ) as Byte[]
			pre( count > 0 )
			return arrived( count, __AddressHandle( 0 ) )
		endfunction

		unsafe function read_some( count as Int64, readonly token as std.task.Token ) as Byte[]
			pre( count > 0 )
			return arrived( count, token.__State( ) )
		endfunction

		' count bytes.  Throws when the end comes first
		unsafe function read_exact( count as Int64 ) as Byte[]
			pre( count >= 0 )
			return exactly( count, __AddressHandle( 0 ) )
		endfunction

		unsafe function read_exact( count as Int64, readonly token as std.task.Token ) as Byte[]
			pre( count >= 0 )
			return exactly( count, token.__State( ) )
		endfunction
	endclass

	' The end of a pipe that is written.  It can be moved but not copied.  Nothing
	' is kept in a buffer.  A write waits until all is written, and throws when
	' nothing reads the pipe any more, or std.task.CancelledError, after which
	' part may have been written
	class PipeWriter
		private var handle as Handle

		' Closed
		function PipeWriter( )
		endfunction

		' Takes a descriptor that does not block, for std.process.__Writer
		unsafe function __Open( fd as Int32 )
			close( )
			handle = __AddressHandle( ( fd as Int64 ) + 1 )
		endfunction

		unsafe function ~PipeWriter( )
			close( )
		endfunction

		unsafe function is_open( ) as Boolean
			return not is_null( handle )
		endfunction

		' The reader then comes to the end.  Closing again does nothing
		unsafe function close( )
			when std.target.os <> "windows" then
				var held = take( handle )
				if not is_null( held ) then
					_ = std.platform.posix.close( ( std.sys.address( held ) - 1 ) as Int32 )
				endif
			endwhen
		endfunction

		unsafe function __Descriptor( ) as Int32
			if is_null( handle ) then
				precondition_violation( "pipe is closed" )
			endif
			return ( std.sys.address( handle ) - 1 ) as Int32
		endfunction

		private unsafe function push( from as Handle, size as Int64, token as Handle )
			var fd = __Descriptor( )
			var count = 0
			var code = 0 as Int32
			var status = __WriteDescriptor( fd, from, size, token, __Never, count, code )
			if status = __DescriptorFailed then
				throw std.process.ProcessError( "Cannot write to the pipe: " + std.platform.posix.error_text( code ), code )
			elseif status <> __DescriptorReady then
				throw std.task.CancelledError( )
			endif
		endfunction

		' A message is the mark, the number of its type, its length and its
		' bytes.  One that is only partly written leaves the reader nothing it can
		' use, so the pipe is then closed
		private unsafe function send_message( readonly value, token as Handle )
			alias T = std.refl.typeof( value )
			var payload = std.binary.encode( value )
			const kind = std.binary.__TypeId( T )
			var frame = std.binary.encode( __MessageMark )
			frame.append_all( std.binary.encode( kind ) )
			var length = payload.size( ) as UInt64
			frame.append_all( std.binary.encode( length ) )
			frame.append_all( payload )
			var fd = __Descriptor( )
			var count = 0
			var code = 0 as Int32
			var status = __WriteDescriptor( fd, std.sys.handle_of( frame ), frame.size( ), token, __Never, count, code )
			if status <> __DescriptorReady then
				if count > 0 then
					close( )
				endif
				if status = __DescriptorFailed then
					throw std.process.ProcessError( "Cannot write to the pipe: " + std.platform.posix.error_text( code ), code )
				endif
				throw std.task.CancelledError( )
			endif
		endfunction

		' Writes value as one message, for PipeReader.receive in a program of the
		' same build
		unsafe function send( readonly value )
			send_message( value, __AddressHandle( 0 ) )
		endfunction

		unsafe function send( readonly value, readonly token as std.task.Token )
			send_message( value, token.__State( ) )
		endfunction

		private unsafe function send_text( readonly text as String, token as Handle )
			var units = text.code_units( )
			push( std.sys.handle_of( units ), units.size( ), token )
		endfunction

		private unsafe function send_bytes( readonly bytes as Byte[], token as Handle )
			var copy = bytes
			push( std.sys.handle_of( copy ), copy.size( ), token )
		endfunction

		unsafe function write( readonly text as String )
			send_text( text, __AddressHandle( 0 ) )
		endfunction

		unsafe function write( readonly text as String, readonly token as std.task.Token )
			send_text( text, token.__State( ) )
		endfunction

		' Writes text and a new line
		unsafe function write_line( readonly text as String )
			send_text( text + "\n", __AddressHandle( 0 ) )
		endfunction

		unsafe function write_line( readonly text as String, readonly token as std.task.Token )
			send_text( text + "\n", token.__State( ) )
		endfunction

		unsafe function write_bytes( readonly bytes as Byte[] )
			send_bytes( bytes, __AddressHandle( 0 ) )
		endfunction

		unsafe function write_bytes( readonly bytes as Byte[], readonly token as std.task.Token )
			send_bytes( bytes, token.__State( ) )
		endfunction

		' Writes the bytes of a view, which std.Sink uses
		unsafe function write( readonly bytes as View( of Byte[] ) )
			push( bytes.__Data( ), bytes.size( ), __AddressHandle( 0 ) )
		endfunction

		function print( readonly value )
			write( std.__Text( value ) )
		endfunction

		function print( format as String const, readonly first, readonly ...rest )
			write( std.__Format( "std.process.PipeWriter.print", format, first, ...rest ) )
		endfunction

		function println( readonly value )
			write_line( std.__Text( value ) )
		endfunction

		function println( format as String const, readonly first, readonly ...rest )
			write_line( std.__Format( "std.process.PipeWriter.println", format, first, ...rest ) )
		endfunction

		function println( )
			write( "\n" )
		endfunction

		function dump( sep as String const, readonly ...args )
			write( std.__Joined( sep, ...args ) )
		endfunction

		function dumpln( sep as String const, readonly ...args )
			write_line( std.__Joined( sep, ...args ) )
		endfunction
	endclass

	unsafe function __Reader( fd as Int32 ) as std.process.PipeReader
		var reader = std.process.PipeReader( )
		reader.__Open( fd )
		return reader
	endfunction

	unsafe function __Writer( fd as Int32 ) as std.process.PipeWriter
		var writer = std.process.PipeWriter( )
		writer.__Open( fd )
		return writer
	endfunction

	' Makes a descriptor from elsewhere ready to be read or written here.  Throws,
	' and leaves it as it was, when it is not open that way
	unsafe function __Adopt( fd as Int32, writes as Boolean )
		when std.target.os = "windows" then
			throw std.process.ProcessError( "Descriptors are not supported on Windows" )
		else
			var what = "Descriptor " + fd as String + " is not open for "
			' The access mode that will not do: O_RDONLY is 0 and O_WRONLY is 1
			var wrong = 1 as Int32
			if writes then
				what = what + "writing"
				wrong = 0 as Int32
			else
				what = what + "reading"
			endif
			' F_GETFL
			var mode = std.platform.posix.fcntl( fd, 3 as Int32, 0 as Int32 )
			if mode < 0 as Int32 then
				var code = __Errno( )
				throw std.process.ProcessError( what + ": " + std.platform.posix.error_text( code ), code )
			endif
			if ( mode & ( 3 as Int32 ) ) = wrong then
				throw std.process.ProcessError( what )
			endif
			' F_SETFD with FD_CLOEXEC
			if not std.platform.posix.set_descriptor_option( fd, 2 as Int32, 1 as Int32 ) or not __SetNonblocking( fd ) then
				var code = __Errno( )
				throw std.process.ProcessError( what + ": " + std.platform.posix.error_text( code ), code )
			endif
			when std.target.os = "macos" then
				if writes then
					' F_SETNOSIGPIPE
					_ = std.platform.posix.set_descriptor_option( fd, 73 as Int32, 1 as Int32 )
				endif
			endwhen
		endwhen
	endfunction

	' Takes over a descriptor that was opened elsewhere, such as by a C library,
	' to read it.  It is closed when the reader is, so nothing else may close it.
	' It is made to not block, which also holds for every other copy of it, even
	' one of another program, and to not go to the programs that this one starts
	unsafe function adopt_reader( fd as Int32 ) as std.process.PipeReader
		std.process.__Adopt( fd, false )
		return std.process.__Reader( fd )
	endfunction

	' The same, to write it
	unsafe function adopt_writer( fd as Int32 ) as std.process.PipeWriter
		std.process.__Adopt( fd, true )
		return std.process.__Writer( fd )
	endfunction

	' The descriptor, or one like it that is at least lowest, so that making
	' those of a child does not write over it
	unsafe function __Above( fd as Int32, lowest as Int32 ) as Int32
		when std.target.os = "windows" then
			return fd
		else
			if fd >= lowest then
				return fd
			endif
			var made = -1 as Int32
			' F_DUPFD_CLOEXEC
			when std.target.os = "macos" and std.target.arch = "aarch64" then
				made = std.platform.posix.fcntl_apple_arm( fd, 67 as Int32, 0, 0, 0, 0, 0, 0, lowest as Int64 )
			elsewhen std.target.os = "macos" then
				made = std.platform.posix.fcntl( fd, 67 as Int32, lowest )
			else
				made = std.platform.posix.fcntl( fd, 1030 as Int32, lowest )
			endwhen
			var code = __Errno( )
			_ = std.platform.posix.close( fd )
			if made < 0 as Int32 then
				throw std.process.ProcessError( "Cannot make a pipe: " + std.platform.posix.error_text( code ), code )
			endif
			return made
		endwhen
	endfunction

	' A pipe from writer to reader.  Our ends do not block, and a child's do.
	' to_child says which a child is to have: -1 neither, 0 the reader, 1 the
	' writer, and 2 both
	unsafe function __MakePipe( reader as Int32 mutable, writer as Int32 mutable, to_child as Int64 )
		var code = __OpenPipe( reader, writer )
		if code <> 0 as Int32 then
			throw std.process.ProcessError( "Cannot make a pipe: " + std.platform.posix.error_text( code ), code )
		endif
		reader = std.process.__Above( reader, 3 as Int32 )
		writer = std.process.__Above( writer, 3 as Int32 )
		var ours_reads = to_child = -1 or to_child = 1
		var ours_writes = to_child = -1 or to_child = 0
		if ( ours_reads and not __SetNonblocking( reader ) ) or ( ours_writes and not __SetNonblocking( writer ) ) then
			code = __Errno( )
			throw std.process.ProcessError( "Cannot make a pipe: " + std.platform.posix.error_text( code ), code )
		endif
		when std.target.os = "macos" then
			' A child that writes gets SIGPIPE as usual: F_SETNOSIGPIPE off
			if not ours_writes and to_child <> -1 then
				_ = std.platform.posix.set_descriptor_option( writer, 73 as Int32, 0 as Int32 )
			endif
		endwhen
	endfunction

	' A pipe with no process, whose ends can go to different tasks
	unsafe function open_pipe( reader as std.process.PipeReader mutable, writer as std.process.PipeWriter mutable )
		var from = 0 as Int32
		var into = 0 as Int32
		std.process.__MakePipe( from, into, -1 )
		reader = std.process.__Reader( from )
		writer = std.process.__Writer( into )
	endfunction

	' Takes an end that the program that started this one passed to it.  One
	' that it got this way is not closed by exec, which claiming sets, so that
	' the programs this one starts do not get it, and it is not taken twice.
	' Nothing this library opens can be taken.  writes says which end it is
	unsafe function __Claim( number as Int64, writes as Boolean )
		when std.target.os = "windows" then
			throw std.process.ProcessError( "Inherited pipes are not supported on Windows yet" )
		else
			var what = "Descriptor " + number as String + " is not a pipe that was passed to this program for "
			if writes then
				what = what + "writing"
			else
				what = what + "reading"
			endif
			if number < 3 or number > 1023 then
				throw std.process.ProcessError( what )
			endif
			var fd = number as Int32
			var lock = __InheritedLock( )
			var expected = 0
			while not __AtomicCompareExchangeAt( lock, expected, 1, __MemoryOrder.acq_rel, __LoadOrder.acquire )
				expected = 0
			wend
			' F_GETFD and F_GETFL
			var closes = std.platform.posix.fcntl( fd, 1 as Int32, 0 as Int32 )
			var mode = std.platform.posix.fcntl( fd, 3 as Int32, 0 as Int32 )
			var wanted = 0 as Int32
			if writes then
				wanted = 1 as Int32
			endif
			var passed = closes = 0 as Int32 and mode >= 0 as Int32 and ( mode & ( 3 as Int32 ) ) = wanted
			if passed then
				when std.target.os = "macos" then
					' ESPIPE from lseek
					passed = std.platform.posix.lseek( fd, 0, 1 as Int32 ) < 0 and __Errno( ) = 29 as Int32
				else
					' F_GETPIPE_SZ, which only a pipe has
					passed = std.platform.posix.fcntl( fd, 1032 as Int32, 0 as Int32 ) > 0 as Int32
				endwhen
			endif
			if passed then
				' F_SETFD with FD_CLOEXEC
				passed = std.platform.posix.set_descriptor_option( fd, 2 as Int32, 1 as Int32 ) and __SetNonblocking( fd )
				when std.target.os = "macos" then
					if writes then
						' F_SETNOSIGPIPE
						_ = std.platform.posix.set_descriptor_option( fd, 73 as Int32, 1 as Int32 )
					endif
				endwhen
			endif
			__AtomicStoreAt( lock, 0, __StoreOrder.release )
			if not passed then
				throw std.process.ProcessError( what )
			endif
		endwhen
	endfunction

	' The end of a pipe that the program that started this one made with
	' pipe_to_child( number ).  It can be taken once
	unsafe function inherited_reader( number as Int64 ) as std.process.PipeReader
		std.process.__Claim( number, false )
		return std.process.__Reader( number as Int32 )
	endfunction

	' The same, for pipe_from_child( number )
	unsafe function inherited_writer( number as Int64 ) as std.process.PipeWriter
		std.process.__Claim( number, true )
		return std.process.__Writer( number as Int32 )
	endfunction

	' What a standard stream of a child is
	enum Stdio
		automatic
		inherit
		pipe
		discard
		merge
	endenum

	' What to run.  It is a value, and holds nothing of the system's
	class Command
		' For isolate: what the program is told it is called, and descriptors of
		' this program that it gets, each at a number
		private var shown = ""
		private var shared_numbers as Int64[]
		private var shared_descriptors as Int32[]

		function __Show( readonly name as String )
			shown = name
		endfunction

		function __Shown( ) as String
			return shown
		endfunction

		function __Share( number as Int64, descriptor as Int32 )
			shared_numbers.append( number )
			shared_descriptors.append( descriptor )
		endfunction

		function __SharedNumbers( ) as Int64[]
			return shared_numbers
		endfunction

		function __SharedDescriptors( ) as Int32[]
			return shared_descriptors
		endfunction

		var program = ""
		var arguments as String[]
		' The directory it starts in.  Empty is this program's
		var directory = ""
		var input = std.process.Stdio.automatic
		var output = std.process.Stdio.automatic
		var errors = std.process.Stdio.automatic
		' The most bytes of output and errors together that run collects, or -1
		' for any number
		var capture_limit = -1
		private var input_path = ""
		private var output_path = ""
		private var errors_path = ""
		private var output_appends = false
		private var errors_appends = false
		' Changes to the environment, in the order they were made
		private var names as String[]
		private var values as String[]
		private var removes as Boolean[]
		private var cleared = false
		' The descriptors of the other pipes, and which of them the child reads
		private var numbers as Int64[]
		private var to_child as Boolean[]

		function Command( )
		endfunction

		function Command( readonly program as String )
			self.program = program
		endfunction

		function Command( readonly program as String, readonly arguments as String[] )
			self.program = program
			self.arguments = arguments
		endfunction

		function set_environment( readonly name as String, readonly value as String )
			names.append( name )
			values.append( value )
			removes.append( false )
		endfunction

		function remove_environment( readonly name as String )
			names.append( name )
			values.append( "" )
			removes.append( true )
		endfunction

		' The child starts with no environment, but what is set after
		function clear_environment( )
			names = String[0]
			values = String[0]
			removes = Boolean[0]
			cleared = true
		endfunction

		' A pipe that the child reads as descriptor number, from 3 to 1023.
		' start makes it, and the Child gives the end that writes
		function pipe_to_child( number as Int64 )
			numbers.append( number )
			to_child.append( true )
		endfunction

		' The same, that the child writes
		function pipe_from_child( number as Int64 )
			numbers.append( number )
			to_child.append( false )
		endfunction

		' For std.process.start
		function __PipeNumbers( ) as Int64[]
			return numbers
		endfunction

		function __ToChild( ) as Boolean[]
			return to_child
		endfunction

		function input_from_file( readonly path as String )
			input_path = path
		endfunction

		function output_to_file( readonly path as String )
			output_path = path
			output_appends = false
		endfunction

		function append_output_to_file( readonly path as String )
			output_path = path
			output_appends = true
		endfunction

		function errors_to_file( readonly path as String )
			errors_path = path
			errors_appends = false
		endfunction

		function append_errors_to_file( readonly path as String )
			errors_path = path
			errors_appends = true
		endfunction

		' For std.process.start
		function __InputPath( ) as String
			return input_path
		endfunction

		function __OutputPath( ) as String
			return output_path
		endfunction

		function __ErrorsPath( ) as String
			return errors_path
		endfunction

		function __Appends( stream as Int64 ) as Boolean
			if stream = 1 then
				return output_appends
			endif
			return errors_appends
		endfunction

		' Whether the child's environment is not just this program's
		function __ChangesEnvironment( ) as Boolean
			return cleared or names.size( ) > 0
		endfunction

		function __Cleared( ) as Boolean
			return cleared
		endfunction

		function __Names( ) as String[]
			return names
		endfunction

		function __Values( ) as String[]
			return values
		endfunction

		function __Removes( ) as Boolean[]
			return removes
		endfunction
	endclass

	' How a process ended
	class ExitStatus
		private var number = 0 as Int32
		private var signalled = false

		function ExitStatus( )
		endfunction

		' From what waitpid gives
		function ExitStatus( status as Int32 )
			if ( status & ( 127 as Int32 ) ) = 0 as Int32 then
				number = ( status >> 8 ) & ( 255 as Int32 )
			else
				number = status & ( 127 as Int32 )
				signalled = true
			endif
		endfunction

		' It ended by itself, with code 0
		function success( ) as Boolean
			return not signalled and number = 0 as Int32
		endfunction

		' What it exited with, and nothing when a signal ended it
		function code( ) as Optional( of Int32 )
			if signalled then
				return Optional( of Int32 )( )
			endif
			return std.some( number )
		endfunction

		' The system's number of the signal that ended it, when one did
		function signal_number( ) as Optional( of Int32 )
			if signalled then
				return std.some( number )
			endif
			return Optional( of Int32 )( )
		endfunction
	endclass

	' A process that was started, which can be moved but not copied.  One that is
	' destroyed while it runs, and was not detached, is ended
	class Child
		' The process number, or null when there is no process
		private var process as Handle
		' Its descriptor plus one, or 0
		private var watch = 0 as Int32
		private var ended = false
		private var status as std.process.ExitStatus
		' The ends of the pipes, which are closed until __SetPipes and once taken
		private var input as std.process.PipeWriter
		private var output as std.process.PipeReader
		private var errors as std.process.PipeReader
		' The other pipes: one of writers and readers is open for each number
		private var numbers as Int64[]
		private var writers as std.process.PipeWriter[]
		private var readers as std.process.PipeReader[]

		' No process
		function Child( )
		endfunction

		unsafe function Child( pid as Int32, watch as Int32 )
			process = __AddressHandle( pid as Int64 )
			self.watch = watch + ( 1 as Int32 )
		endfunction

		' A destructor cannot throw or be cancelled: it asks the process to end,
		' waits a short time, then ends it
		unsafe function ~Child( )
			' Closed first, as a process can be waiting on one
			close_writers( )
			output.close( )
			errors.close( )
			for n = 0 to readers.size( )
				readers[n].close( )
			next
			if not is_null( process ) and not ended then
				when std.target.os <> "windows" then
					var pid = std.sys.address( process ) as Int32
					_ = reap( )
					if not ended then
						' SIGTERM
						_ = std.platform.posix.kill( pid, 15 as Int32 )
						__BeginBlocked( )
						var deadline = __TimeAfter( 2000000000 )
						while not ended and __Now( ) < deadline
							var fds as std.platform.posix.PollFd[]
							var one = std.platform.posix.PollFd( )
							one.fd = watch - ( 1 as Int32 )
							one.events = 1 as Int16
							fds.append( one )
							var wait = __PollTime( deadline )
							if watch = 0 as Int32 and wait > 10 as Int32 then
								wait = 10 as Int32
							endif
							_ = std.platform.posix.poll( fds, 1 as UInt64, wait )
							' Another has collected it, as when SIGCHLD is ignored
							if reap( ) <> 0 as Int32 then
								ended = true
							endif
						wend
						if not ended then
							' SIGKILL
							_ = std.platform.posix.kill( pid, 9 as Int32 )
							var ignored = 0 as Int32
							' EINTR
							while std.platform.posix.waitpid( pid, ignored, 0 as Int32 ) < 0 as Int32 and __Errno( ) = 4 as Int32
							wend
						endif
						__EndBlocked( )
					endif
				endwhen
			endif
			close_watch( )
		endfunction

		' For std.process.start: takes the descriptors, each -1 when there is none
		unsafe function __SetPipes( input_fd as Int32, output_fd as Int32, errors_fd as Int32 )
			if input_fd >= 0 as Int32 then
				input = std.process.__Writer( input_fd )
			endif
			if output_fd >= 0 as Int32 then
				output = std.process.__Reader( output_fd )
			endif
			if errors_fd >= 0 as Int32 then
				errors = std.process.__Reader( errors_fd )
			endif
		endfunction

		unsafe function __AddPipe( number as Int64, writer as Int32, reader as Int32 )
			numbers.append( number )
			var held_writer = std.process.PipeWriter( )
			var held_reader = std.process.PipeReader( )
			if writer >= 0 as Int32 then
				held_writer = std.process.__Writer( writer )
			endif
			if reader >= 0 as Int32 then
				held_reader = std.process.__Reader( reader )
			endif
			writers.append( held_writer )
			readers.append( held_reader )
		endfunction

		' The end of pipe_to_child( number ), which is given once
		unsafe function take_writer( number as Int64 ) as std.process.PipeWriter
			var at = -1
			for n = 0 to numbers.size( )
				if numbers[n] = number and writers[n].is_open( ) then
					at = n
				endif
			next
			if at < 0 then
				precondition_violation( "there is no pipe to the child to take with that number" )
			endif
			return take( writers[at] )
		endfunction

		' The end of pipe_from_child( number ), which is given once
		unsafe function take_reader( number as Int64 ) as std.process.PipeReader
			var at = -1
			for n = 0 to numbers.size( )
				if numbers[n] = number and readers[n].is_open( ) then
					at = n
				endif
			next
			if at < 0 then
				precondition_violation( "there is no pipe from the child to take with that number" )
			endif
			return take( readers[at] )
		endfunction

		' What was not taken, so that the child comes to the end of it
		private unsafe function close_writers( )
			input.close( )
			for n = 0 to writers.size( )
				writers[n].close( )
			next
		endfunction

		' The end of a pipe setting, which is given once
		unsafe function take_input( ) as std.process.PipeWriter
			if not input.is_open( ) then
				precondition_violation( "there is no input pipe to take" )
			endif
			return take( input )
		endfunction

		unsafe function take_output( ) as std.process.PipeReader
			if not output.is_open( ) then
				precondition_violation( "there is no output pipe to take" )
			endif
			return take( output )
		endfunction

		unsafe function take_errors( ) as std.process.PipeReader
			if not errors.is_open( ) then
				precondition_violation( "there is no errors pipe to take" )
			endif
			return take( errors )
		endfunction

		private unsafe function close_watch( )
			when std.target.os <> "windows" then
				if watch > 0 as Int32 then
					_ = std.platform.posix.close( watch - ( 1 as Int32 ) )
					watch = 0 as Int32
				endif
			endwhen
		endfunction

		private unsafe function check_process( )
			if is_null( process ) then
				precondition_violation( "there is no process" )
			endif
		endfunction

		' Takes the status if the process has ended, without waiting.  Gives 0, or
		' the errno of why it cannot be had.  It does not throw, as the destructor
		' uses it
		private unsafe function reap( ) as Int32
			when std.target.os <> "windows" then
				if not ended then
					var found = 0 as Int32
					var pid = std.sys.address( process ) as Int32
					' WNOHANG
					var got = std.platform.posix.waitpid( pid, found, 1 as Int32 )
					if got = pid then
						status = std.process.ExitStatus( found )
						ended = true
					elseif got < 0 as Int32 then
						var code = __Errno( )
						' EINTR
						if code <> 4 as Int32 then
							return code
						endif
					endif
				endif
			endwhen
			return 0 as Int32
		endfunction

		' The same, and whether it has ended
		private unsafe function collect( ) as Boolean
			var code = reap( )
			if code <> 0 as Int32 then
				throw std.process.ProcessError( "Cannot wait for the process: " + std.platform.posix.error_text( code ), code )
			endif
			return ended
		endfunction

		' Waits until it ends or the time, and gives whether it ended.  Throws when
		' the task or the token is cancelled
		private unsafe function wait_until( token as Handle, time as Int64 ) as Boolean
			check_process( )
			while not collect( )
				if __TokenIsCancelled( __CurrentToken( ) ) or __TokenIsCancelled( token ) then
					throw std.task.CancelledError( )
				endif
				if time <> __Never and __Now( ) >= time then
					return false
				endif
				var fds as std.platform.posix.PollFd[]
				var deadline = time
				if watch > 0 as Int32 then
					var one = std.platform.posix.PollFd( )
					one.fd = watch - ( 1 as Int32 )
					one.events = 1 as Int16
					fds.append( one )
				else
					var soon = __TimeAfter( 10000000 )
					if soon < deadline then
						deadline = soon
					endif
				endif
				var code = 0 as Int32
				if __WaitForDescriptors( fds, token, deadline, code ) = __DescriptorFailed then
					throw std.process.ProcessError( "Cannot wait for the process: " + std.platform.posix.error_text( code ), code )
				endif
			wend
			return true
		endfunction

		' For a pipeline
		function __HasEnded( ) as Boolean
			return ended
		endfunction

		unsafe function __By( token as Handle, time as Int64 ) as Boolean
			return wait_until( token, time )
		endfunction

		' Asks it to end, if it can still be asked.  Does not throw
		unsafe function __Terminate( )
			when std.target.os <> "windows" then
				if not is_null( process ) and not ended then
					_ = std.platform.posix.kill( std.sys.address( process ) as Int32, 15 as Int32 )
				endif
			endwhen
		endfunction

		' For std.process.run, whose token may be none
		unsafe function __Wait( token as Handle ) as std.process.ExitStatus
			close_writers( )
			_ = wait_until( token, __Never )
			return status
		endfunction

		' Waits for it to end.  Asking again gives the same
		unsafe function wait( ) as std.process.ExitStatus
			close_writers( )
			_ = wait_until( __AddressHandle( 0 ), __Never )
			return status
		endfunction

		' Cancelling stops the wait, not the process
		unsafe function wait( readonly token as std.task.Token ) as std.process.ExitStatus
			close_writers( )
			_ = wait_until( token.__State( ), __Never )
			return status
		endfunction

		private unsafe function status_by( token as Handle, time as Int64 ) as Optional( of std.process.ExitStatus )
			if wait_until( token, time ) then
				return std.some( status )
			endif
			return Optional( of std.process.ExitStatus )( )
		endfunction

		' Nothing when it has not ended within the time
		unsafe function wait_for( of R, P )( time as std.time.BasicDuration( of R, P ) ) as Optional( of std.process.ExitStatus )
			return status_by( __AddressHandle( 0 ), __TimeAfter( time.ceil( std.time.Duration ).count( ) ) )
		endfunction

		unsafe function wait_for( of R, P )( time as std.time.BasicDuration( of R, P ), readonly token as std.task.Token ) as Optional( of std.process.ExitStatus )
			return status_by( token.__State( ), __TimeAfter( time.ceil( std.time.Duration ).count( ) ) )
		endfunction

		' The status, if it has ended
		unsafe function poll( ) as Optional( of std.process.ExitStatus )
			check_process( )
			if collect( ) then
				return std.some( status )
			endif
			return Optional( of std.process.ExitStatus )( )
		endfunction

		private unsafe function send_number( number as Int32 )
			check_process( )
			when std.target.os <> "windows" then
				' Its number can be another process's once the status is taken
				if ended then
					throw std.process.ProcessError( "The process has ended" )
				endif
				if std.platform.posix.kill( std.sys.address( process ) as Int32, number ) <> 0 as Int32 then
					var code = __Errno( )
					throw std.process.ProcessError( "Cannot signal the process: " + std.platform.posix.error_text( code ), code )
				endif
			endwhen
		endfunction

		unsafe function send( signal as std.signal.Signal )
			var number = __SignalNumber( signal as Int64 )
			if number = 0 as Int32 then
				throw std.process.ProcessError( "The target does not have this signal" )
			endif
			send_number( number )
		endfunction

		' Asks it to end, with SIGTERM
		unsafe function terminate( )
			send_number( 15 as Int32 )
		endfunction

		' Ends it, with SIGKILL
		unsafe function kill( )
			send_number( 9 as Int32 )
		endfunction

		' Lets it run on.  It is collected when it ends, and there is then no
		' process here
		unsafe function detach( )
			check_process( )
			if not collect( ) then
				if not __ReapLater( std.sys.address( process ) as Int32, watch - ( 1 as Int32 ) ) then
					throw std.process.ProcessError( "Cannot detach the process" )
				endif
				watch = 0 as Int32
			endif
			close_watch( )
			process = __AddressHandle( 0 )
			ended = false
		endfunction

		' The process's number
		unsafe function id( ) as Int64
			check_process( )
			return std.sys.address( process )
		endfunction
	endclass

	' Text for C cannot hold a 0, which would end it early
	function __CheckText( readonly text as String, readonly what as String )
		foreach unit in text.code_units( )
			if unit = 0 as Char8 then
				throw std.process.ProcessError( what + " has a 0 in it" )
			endif
		next
	endfunction

	' Adds an entry of an array of C strings, which are kept together in units
	function __AddText( units as Char8[] mutable, starts as Int64[] mutable, readonly text as String )
		starts.append( units.size( ) )
		units.append_all( text.code_units( ) )
		units.append( 0 as Char8 )
	endfunction

	' C's array of the texts in units, which has to stay where it is while used
	unsafe function __Pointers( units as Char8[] mutable, readonly starts as Int64[] ) as Int64[]
		var pointers as Int64[]
		var base = std.sys.address( units )
		foreach start in starts
			pointers.append( base + start )
		next
		pointers.append( 0 )
		return pointers
	endfunction

	' Whether the entry of units at start is for name
	function __IsNamed( readonly units as Char8[], start as Int64, readonly name as String ) as Boolean
		var wanted = name.code_units( )
		if start + wanted.size( ) >= units.size( ) then
			return false
		endif
		for n = 0 to wanted.size( )
			if units[start + n] <> wanted[n] then
				return false
			endif
		next
		return units[start + wanted.size( )] = 61 as Char8
	endfunction

	' The child's environment: this program's, or none, with the changes
	unsafe function __ChildEnvironment( readonly command as std.process.Command, units as Char8[] mutable, starts as Int64[] mutable )
		var names = command.__Names( )
		var values = command.__Values( )
		var removes = command.__Removes( )
		if not command.__Cleared( ) then
			var entries = __Environment( )
			var n = 0
			loop
				var entry as Handle[]
				std.copy_from_handle( std.sys.offset( entries, n * 8 ), 1, entry )
				if is_null( entry[0] ) then
					break
				endif
				' The bytes as they are, which need not be UTF-8
				var text as Char8[]
				std.copy_from_handle( entry[0], std.platform.posix.strlen_of( entry[0] ) as Int64, text )
				var changed = false
				foreach name in names
					if std.process.__IsNamed( text, 0, name ) then
						changed = true
					endif
				next
				if not changed then
					starts.append( units.size( ) )
					units.append_all( text )
					units.append( 0 as Char8 )
				endif
				n = n + 1
			endloop
		endif
		for n = 0 to names.size( )
			std.process.__CheckText( names[n], "The name of an environment variable" )
			std.process.__CheckText( values[n], "An environment variable" )
			if names[n].size( ) = 0 or names[n].code_units( ).find( 61 as Char8 ).has_value( ) then
				throw std.process.ProcessError( "Not a name of an environment variable: " + names[n] )
			endif
			' The last change to a name is the one that counts
			var last = true
			for later = n + 1 to names.size( )
				if names[later] = names[n] then
					last = false
				endif
			next
			if last and not removes[n] then
				std.process.__AddText( units, starts, names[n] + "=" + values[n] )
			endif
		next
	endfunction

	' Where to look for a program with no / in its name: the child's PATH
	unsafe function __SearchPath( readonly units as Char8[], readonly starts as Int64[], changed as Boolean ) as String
		if not changed then
			var found = ""
			if std.platform.posix.environment( "PATH", found ) then
				return found
			endif
			return "/bin:/usr/bin"
		endif
		foreach start in starts
			if std.process.__IsNamed( units, start, "PATH" ) then
				var at = start + 5
				var path as Char8[]
				while units[at] <> 0 as Char8
					path.append( units[at] )
					at = at + 1
				wend
				return String( path )
			endif
		next
		return "/bin:/usr/bin"
	endfunction

	' Says how one standard stream of the child is made
	unsafe function __AddStream( actions as Handle, fd as Int32, stdio as std.process.Stdio, readonly path as String, appends as Boolean, child_end as Int32 )
		when std.target.os <> "windows" then
			' O_WRONLY, O_CREAT, O_TRUNC and O_APPEND
			var write_flags = 1 as Int32 | 64 as Int32 | 512 as Int32
			var append_flags = 1 as Int32 | 64 as Int32 | 1024 as Int32
			if std.target.os = "macos" then
				write_flags = 1 as Int32 | 512 as Int32 | 1024 as Int32
				append_flags = 1 as Int32 | 512 as Int32 | 8 as Int32
			endif
			var result = 0 as Int32
			if path.size( ) > 0 then
				if stdio <> std.process.Stdio.automatic then
					throw std.process.ProcessError( "A stream is redirected in two ways" )
				endif
				std.process.__CheckText( path, "The path of a redirection" )
				var flags = 0 as Int32
				if fd <> 0 as Int32 then
					flags = write_flags
					if appends then
						flags = append_flags
					endif
				endif
				result = std.platform.posix.posix_spawn_file_actions_addopen( actions, fd, path, flags, 438 as UInt32 )
			else
				switch stdio
				case std.process.Stdio.automatic, std.process.Stdio.inherit
					when std.target.os = "macos" then
						result = std.platform.posix.posix_spawn_file_actions_addinherit_np( actions, fd )
					endwhen
				case std.process.Stdio.pipe
					result = std.platform.posix.posix_spawn_file_actions_adddup2( actions, child_end, fd )
				case std.process.Stdio.discard
					var flags = 0 as Int32
					if fd <> 0 as Int32 then
						flags = 1 as Int32
					endif
					result = std.platform.posix.posix_spawn_file_actions_addopen( actions, fd, "/dev/null", flags, 0 as UInt32 )
				case std.process.Stdio.merge
					if fd <> 2 as Int32 then
						throw std.process.ProcessError( "Only errors can be merged, into the output" )
					endif
					result = std.platform.posix.posix_spawn_file_actions_adddup2( actions, 1 as Int32, 2 as Int32 )
				endswitch
			endif
			if result <> 0 as Int32 then
				throw std.process.ProcessError( "Cannot redirect: " + std.platform.posix.error_text( result ), result )
			endif
		endwhen
	endfunction

	' The file actions and attributes of a spawn, which are given back at the end
	class __SpawnSettings
		private var actions_memory as Int64[const 64]
		private var attributes_memory as Int64[const 64]

		unsafe function __SpawnSettings( )
			when std.target.os <> "windows" then
				std.ensure( std.platform.posix.posix_spawn_file_actions_init( actions( ) ) = 0 as Int32, "file actions" )
				std.ensure( std.platform.posix.posix_spawnattr_init( attributes( ) ) = 0 as Int32, "spawn attributes" )
			endwhen
		endfunction

		unsafe function ~__SpawnSettings( )
			when std.target.os <> "windows" then
				_ = std.platform.posix.posix_spawn_file_actions_destroy( actions( ) )
				_ = std.platform.posix.posix_spawnattr_destroy( attributes( ) )
			endwhen
		endfunction

		unsafe function actions( ) as Handle
			return std.sys.handle_to( actions_memory )
		endfunction

		unsafe function attributes( ) as Handle
			return std.sys.handle_to( attributes_memory )
		endfunction
	endclass

	' The pipes of a spawn.  The ends still held are closed at the end
	' A copy of a descriptor, at least lowest, which programs do not inherit
	unsafe function __Duplicate( fd as Int32, lowest as Int32 ) as Int32
		when std.target.os = "windows" then
			return fd
		else
			var made = -1 as Int32
			' F_DUPFD_CLOEXEC
			when std.target.os = "macos" and std.target.arch = "aarch64" then
				made = std.platform.posix.fcntl_apple_arm( fd, 67 as Int32, 0, 0, 0, 0, 0, 0, lowest as Int64 )
			elsewhen std.target.os = "macos" then
				made = std.platform.posix.fcntl( fd, 67 as Int32, lowest )
			else
				made = std.platform.posix.fcntl( fd, 1030 as Int32, lowest )
			endwhen
			if made < 0 as Int32 then
				var code = __Errno( )
				throw std.process.ProcessError( "Cannot pass descriptor " + ( fd as Int64 ) as String + ": " + std.platform.posix.error_text( code ), code )
			endif
			return made
		endwhen
	endfunction

	class __SpawnPipes
		' Each plus one, or 0
		private var ours as Int32[const 3]
		private var child as Int32[const 3]
		' The same of the other pipes
		private var passed_ours as Int32[]
		private var passed_child as Int32[]
		private var extra as Int32[]

		function __SpawnPipes( )
		endfunction

		unsafe function ~__SpawnPipes( )
			when std.target.os <> "windows" then
				for n = 0 to 3
					if ours[n] > 0 as Int32 then
						_ = std.platform.posix.close( ours[n] - ( 1 as Int32 ) )
					endif
					if child[n] > 0 as Int32 then
						_ = std.platform.posix.close( child[n] - ( 1 as Int32 ) )
					endif
				next
				foreach held in passed_ours
					if held > 0 as Int32 then
						_ = std.platform.posix.close( held - ( 1 as Int32 ) )
					endif
				next
				foreach held in passed_child
					_ = std.platform.posix.close( held - ( 1 as Int32 ) )
				next
				foreach held in extra
					_ = std.platform.posix.close( held - ( 1 as Int32 ) )
				next
			endwhen
		endfunction

		' Closes fd with the child's ends
		function hold( fd as Int32 )
			extra.append( fd + ( 1 as Int32 ) )
		endfunction

		unsafe function make( input as std.process.Stdio, output as std.process.Stdio, errors as std.process.Stdio )
			if input = std.process.Stdio.pipe then
				var reader = 0 as Int32
				var writer = 0 as Int32
				std.process.__MakePipe( reader, writer, 0 )
				child[0] = reader + ( 1 as Int32 )
				ours[0] = writer + ( 1 as Int32 )
			endif
			if output = std.process.Stdio.pipe then
				from_child( 1 )
			endif
			if errors = std.process.Stdio.pipe then
				from_child( 2 )
			endif
		endfunction

		private unsafe function from_child( stream as Int64 )
			var reader = 0 as Int32
			var writer = 0 as Int32
			std.process.__MakePipe( reader, writer, 1 )
			ours[stream] = reader + ( 1 as Int32 )
			child[stream] = writer + ( 1 as Int32 )
		endfunction

		' A pipe for the child, whose end is at least lowest
		unsafe function pass( to_child as Boolean, lowest as Int32 )
			var reader = 0 as Int32
			var writer = 0 as Int32
			var theirs = 0
			if not to_child then
				theirs = 1
			endif
			std.process.__MakePipe( reader, writer, theirs )
			if to_child then
				passed_ours.append( writer + ( 1 as Int32 ) )
				passed_child.append( std.process.__Above( reader, lowest ) + ( 1 as Int32 ) )
			else
				passed_ours.append( reader + ( 1 as Int32 ) )
				passed_child.append( std.process.__Above( writer, lowest ) + ( 1 as Int32 ) )
			endif
		endfunction

		function passed_theirs( n as Int64 ) as Int32
			return passed_child[n] - ( 1 as Int32 )
		endfunction

		function take_passed( n as Int64 ) as Int32
			var fd = passed_ours[n] - ( 1 as Int32 )
			passed_ours[n] = 0 as Int32
			return fd
		endfunction

		' The child's end, or -1
		function theirs( stream as Int64 ) as Int32
			return child[stream] - ( 1 as Int32 )
		endfunction

		' Our end, or -1, which the caller then closes
		function take_ours( stream as Int64 ) as Int32
			var fd = ours[stream] - ( 1 as Int32 )
			ours[stream] = 0 as Int32
			return fd
		endfunction
	endclass

	' from and into are the descriptors that join it to the stages before and
	' after it in a pipeline, or -1
	unsafe function __Spawn( readonly command as std.process.Command, from as Int32, into as Int32 ) as std.process.Child
		when std.target.os = "windows" then
			throw std.process.ProcessError( "Starting processes is not supported on Windows yet" )
		else
			if command.program.size( ) = 0 then
				throw std.process.ProcessError( "There is no program to start" )
			endif
			std.process.__CheckText( command.program, "The program" )
			std.process.__CheckText( command.directory, "The directory" )

			var argument_units as Char8[]
			var argument_starts as Int64[]
			var shown = command.__Shown( )
			if shown.size( ) = 0 then
				shown = command.program
			endif
			std.process.__AddText( argument_units, argument_starts, shown )
			foreach argument in command.arguments
				std.process.__CheckText( argument, "An argument" )
				std.process.__AddText( argument_units, argument_starts, argument )
			next
			var arguments = std.process.__Pointers( argument_units, argument_starts )

			var changed = command.__ChangesEnvironment( )
			var units as Char8[]
			var starts as Int64[]
			if changed then
				std.process.__ChildEnvironment( command, units, starts )
			endif
			var pointers = Int64[1]
			if changed then
				pointers = std.process.__Pointers( units, starts )
			endif
			var environment = __Environment( )
			if changed then
				environment = std.sys.handle_of( pointers )
			endif

			var settings = std.process.__SpawnSettings( )
			var actions = settings.actions( )
			var attributes = settings.attributes( )
			' Our ends are closed if anything fails, and the child's in any case
			var pipes = std.process.__SpawnPipes( )
			var input = command.input
			var input_end = -1 as Int32
			var output = command.output
			var output_end = -1 as Int32
			if from >= 0 as Int32 then
				input = std.process.Stdio.automatic
			endif
			if into >= 0 as Int32 then
				output = std.process.Stdio.automatic
			endif
			pipes.make( input, output, command.errors )
			input_end = pipes.theirs( 0 )
			output_end = pipes.theirs( 1 )
			if from >= 0 as Int32 then
				input = std.process.Stdio.pipe
				input_end = from
			endif
			if into >= 0 as Int32 then
				output = std.process.Stdio.pipe
				output_end = into
			endif
			std.process.__AddStream( actions, 0 as Int32, input, command.__InputPath( ), false, input_end )
			std.process.__AddStream( actions, 1 as Int32, output, command.__OutputPath( ), command.__Appends( 1 ), output_end )
			std.process.__AddStream( actions, 2 as Int32, command.errors, command.__ErrorsPath( ), command.__Appends( 2 ), pipes.theirs( 2 ) )

			' The other pipes.  Their ends here are above all of the numbers, so
			' putting one at its number does not write over another
			var numbers = command.__PipeNumbers( )
			var to_child = command.__ToChild( )
			var highest = 2
			for n = 0 to numbers.size( )
				if numbers[n] < 3 or numbers[n] > 1023 then
					throw std.process.ProcessError( "The number of a passed pipe is from 3 to 1023, not " + numbers[n] as String )
				endif
				for earlier = 0 to n
					if numbers[earlier] = numbers[n] then
						throw std.process.ProcessError( "Two pipes are passed as " + numbers[n] as String )
					endif
				next
				if numbers[n] > highest then
					highest = numbers[n]
				endif
			next
			var shared = command.__SharedNumbers( )
			var descriptors = command.__SharedDescriptors( )
			foreach number in shared
				if numbers.contains( number ) then
					throw std.process.ProcessError( "Two things are passed as " + number as String )
				endif
				if number > highest then
					highest = number
				endif
			next
			for n = 0 to shared.size( )
				' A copy above all of the numbers, as with the pipes
				var held = std.process.__Duplicate( descriptors[n], highest as Int32 + ( 1 as Int32 ) )
				pipes.hold( held )
				var result = std.platform.posix.posix_spawn_file_actions_adddup2( actions, held, shared[n] as Int32 )
				if result <> 0 as Int32 then
					throw std.process.ProcessError( "Cannot pass a descriptor: " + std.platform.posix.error_text( result ), result )
				endif
			next
			for n = 0 to numbers.size( )
				pipes.pass( to_child[n], highest as Int32 + ( 1 as Int32 ) )
				var result = std.platform.posix.posix_spawn_file_actions_adddup2( actions, pipes.passed_theirs( n ), numbers[n] as Int32 )
				if result <> 0 as Int32 then
					throw std.process.ProcessError( "Cannot pass a pipe: " + std.platform.posix.error_text( result ), result )
				endif
			next

			' After the redirections, whose relative paths are from this program's
			' directory
			if command.directory.size( ) > 0 then
				var result = std.platform.posix.posix_spawn_file_actions_addchdir_np( actions, command.directory )
				if result <> 0 as Int32 then
					throw std.process.ProcessError( "Cannot set the directory: " + std.platform.posix.error_text( result ), result )
				endif
			endif

			' POSIX_SPAWN_SETSIGMASK and SETSIGDEF: no signal is blocked in the
			' child, and SIGPIPE ends it, even if it is ignored here
			var flags = 8 as Int16 | 4 as Int16
			var mask_memory as Int64[const 16]
			var mask = std.sys.handle_to( mask_memory )
			_ = std.platform.posix.sigemptyset( mask )
			_ = std.platform.posix.posix_spawnattr_setsigmask( attributes, mask )
			_ = std.platform.posix.sigaddset( mask, 13 as Int32 )
			_ = std.platform.posix.posix_spawnattr_setsigdefault( attributes, mask )
			when std.target.os = "macos" then
				' POSIX_SPAWN_CLOEXEC_DEFAULT
				flags = flags | 16384 as Int16
			else
				' What is between the passed pipes, and then all above them
				for fd = 3 to highest + 1
					if not numbers.contains( fd ) and not shared.contains( fd ) then
						_ = std.platform.posix.posix_spawn_file_actions_addclose( actions, fd as Int32 )
					endif
				next
				_ = std.platform.posix.posix_spawn_file_actions_addclosefrom_np( actions, highest as Int32 + ( 1 as Int32 ) )
			endwhen
			_ = std.platform.posix.posix_spawnattr_setflags( attributes, flags )

			var pid = 0 as Int32
			var result = 0 as Int32
			if command.program.code_units( ).find( 47 as Char8 ).has_value( ) then
				result = std.platform.posix.posix_spawn( pid, command.program, actions, attributes, arguments, environment )
			else
				' ENOENT
				result = 2 as Int32
				var denied = false
				var path = std.process.__SearchPath( units, starts, changed )
				var directory as Char8[]
				var all = path.code_units( )
				for n = 0 to all.size( ) + 1
					if n < all.size( ) and all[n] <> 58 as Char8 then
						directory.append( all[n] )
						continue
					endif
					var candidate = String( directory )
					directory = Char8[0]
					if candidate.size( ) = 0 then
						candidate = "."
					endif
					candidate = candidate + "/" + command.program
					' A relative one is looked at from the child's directory
					var looked = candidate
					if command.directory.size( ) > 0 and candidate.code_units( )[0] <> 47 as Char8 then
						looked = command.directory + "/" + candidate
					endif
					' X_OK
					if std.platform.posix.access( looked, 1 as Int32 ) <> 0 as Int32 then
						' EACCES
						if __Errno( ) = 13 as Int32 then
							denied = true
						endif
						continue
					endif
					result = std.platform.posix.posix_spawn( pid, candidate, actions, attributes, arguments, environment )
					' ENOENT, EACCES and ENOTDIR try the next
					if result = 13 as Int32 then
						denied = true
					elseif result <> 2 as Int32 and result <> 20 as Int32 then
						break
					endif
				next
				if denied and ( result = 2 as Int32 or result = 20 as Int32 ) then
					result = 13 as Int32
				endif
			endif
			if result <> 0 as Int32 then
				throw std.process.ProcessError( "Cannot start " + command.program + ": " + std.platform.posix.error_text( result ), result )
			endif
			var child = std.process.Child( pid, __ProcessDescriptor( pid ) )
			child.__SetPipes( pipes.take_ours( 0 ), pipes.take_ours( 1 ), pipes.take_ours( 2 ) )
			for n = 0 to numbers.size( )
				if to_child[n] then
					child.__AddPipe( numbers[n], pipes.take_passed( n ), -1 as Int32 )
				else
					child.__AddPipe( numbers[n], -1 as Int32, pipes.take_passed( n ) )
				endif
			next
			return child
		endwhen
	endfunction

	' Starts the program, and does not wait for it
	unsafe function start( readonly command as std.process.Command ) as std.process.Child
		return std.process.__Spawn( command, -1 as Int32, -1 as Int32 )
	endfunction

	' What run gives: how the program ended, and what it wrote
	class Result
		var status as std.process.ExitStatus
		var output as Byte[]
		var errors as Byte[]

		function success( ) as Boolean
			return status.success( )
		endfunction

		' Bytes that are not UTF-8 become U+FFFD
		function output_text( ) as String
			return std.process.__BytesText( output )
		endfunction

		function errors_text( ) as String
			return std.process.__BytesText( errors )
		endfunction

		' Throws std.process.ExitError when it did not succeed
		function check( )
			if not status.success( ) then
				throw std.process.ExitError( status, output, errors )
			endif
		endfunction

		' check( ), which then gives the result back
		function checked( ) as std.process.Result
			check( )
			return self
		endfunction
	endclass

	' A program that did not succeed, with what it wrote
	class ExitError
		var status as std.process.ExitStatus
		var output as Byte[]
		var errors as Byte[]
		' Which command of a pipeline it was, from 0
		var stage = 0

		function ExitError( )
		endfunction

		function ExitError( readonly status as std.process.ExitStatus, readonly output as Byte[], readonly errors as Byte[] )
			self.status = status
			self.output = output
			self.errors = errors
		endfunction

		function ExitError( readonly status as std.process.ExitStatus, readonly output as Byte[], readonly errors as Byte[], stage as Int64 )
			self.status = status
			self.output = output
			self.errors = errors
			self.stage = stage
		endfunction

		function message( ) as String
			if status.code( ).has_value( ) then
				return "The process exited with code " + status.code( ).value( ) as String
			endif
			return "The process was ended by signal " + status.signal_number( ).value( ) as String
		endfunction
	endclass

	unsafe function __BytesText( readonly bytes as Byte[] ) as String
		var copy = bytes
		var units as Char8[]
		std.copy_from_handle( std.sys.handle_of( copy ), copy.size( ), units )
		return __DecodeLossy( units )
	endfunction

	' Reads what there is into collected.  Closes the pipe at its end
	unsafe function __Collect( reader as std.process.PipeReader mutable, collected as Byte[] mutable )
		when std.target.os <> "windows" then
			var chunk = Byte[65536]
			var got = std.platform.posix.read_memory( reader.__Descriptor( ), std.sys.handle_of( chunk ), 65536 as UInt64 )
			if got > 0 then
				chunk.resize( got )
				collected.append_all( chunk )
			elseif got = 0 then
				reader.close( )
			else
				var code = __Errno( )
				' EINTR
				if code <> 4 as Int32 and code <> __WouldBlock( ) then
					throw std.process.ProcessError( "Cannot read the pipe: " + std.platform.posix.error_text( code ), code )
				endif
			endif
		endwhen
	endfunction

	' Writes the input and reads all of the pipes until each is at its end.
	' Those that are closed are left out
	unsafe function __Exchange( writer as std.process.PipeWriter mutable, readonly input as Byte[], readers as std.process.PipeReader[] mutable, collected as Byte[][] mutable, limit as Int64, token as Handle )
		when std.target.os <> "windows" then
			var bytes = input
			var sent = 0
			var total = 0
			loop
				if writer.is_open( ) and sent = bytes.size( ) then
					writer.close( )
				endif
				var fds as std.platform.posix.PollFd[]
				var one = std.platform.posix.PollFd( )
				' Which reader each is, or -1 for the writer
				var which as Int64[]
				if writer.is_open( ) then
					one.fd = writer.__Descriptor( )
					one.events = 4 as Int16
					fds.append( one )
					which.append( -1 )
				endif
				for n = 0 to readers.size( )
					if readers[n].is_open( ) then
						one.fd = readers[n].__Descriptor( )
						one.events = 1 as Int16
						fds.append( one )
						which.append( n )
					endif
				next
				if fds.size( ) = 0 then
					break
				endif
				var code = 0 as Int32
				var ready = __WaitForDescriptors( fds, token, __Never, code )
				if ready = __DescriptorFailed then
					throw std.process.ProcessError( "Cannot wait for the process: " + std.platform.posix.error_text( code ), code )
				elseif ready <> __DescriptorReady then
					throw std.task.CancelledError( )
				endif
				for at = 0 to which.size( )
					if fds[at].revents = 0 as Int16 then
						continue
					endif
					var n = which[at]
					if n >= 0 then
						var before = collected[n].size( )
						std.process.__Collect( readers[n], collected[n] )
						total = total + collected[n].size( ) - before
						continue
					endif
					var written = __WriteWithoutSignal( writer.__Descriptor( ), std.sys.offset( std.sys.handle_of( bytes ), sent ), bytes.size( ) - sent, code )
					if written >= 0 then
						sent = sent + written
					elseif code = 32 as Int32 then
						' EPIPE: it does not want the rest
						writer.close( )
					elseif code <> 4 as Int32 and code <> __WouldBlock( ) then
						throw std.process.ProcessError( "Cannot write to the process: " + std.platform.posix.error_text( code ), code )
					endif
				next
				if limit >= 0 and total > limit then
					throw std.process.ProcessError( "The process wrote more than the capture_limit" )
				endif
			endloop
		endwhen
	endfunction

	' Starts the command, gives it the input, collects what it writes and waits
	' for it.  has_input says whether the caller passed one
	unsafe function __Run( readonly command as std.process.Command, readonly input as Byte[], has_input as Boolean, token as Handle ) as std.process.Result
		var result = std.process.Result( )
		when std.target.os = "windows" then
			throw std.process.ProcessError( "Starting processes is not supported on Windows yet" )
		else
			if __TokenIsCancelled( __CurrentToken( ) ) or __TokenIsCancelled( token ) then
				throw std.task.CancelledError( )
			endif
			var settings = command
			if command.__PipeNumbers( ).size( ) > 0 then
				throw std.process.ProcessError( "run has nothing for the other end of a passed pipe: use start" )
			endif
			if has_input and ( command.__InputPath( ).size( ) > 0 or ( command.input <> std.process.Stdio.automatic and command.input <> std.process.Stdio.pipe ) ) then
				throw std.process.ProcessError( "The input is given in two ways" )
			endif
			if command.input = std.process.Stdio.automatic and command.__InputPath( ).size( ) = 0 then
				settings.input = std.process.Stdio.pipe
			endif
			if command.output = std.process.Stdio.automatic and command.__OutputPath( ).size( ) = 0 then
				settings.output = std.process.Stdio.pipe
			endif
			if command.errors = std.process.Stdio.automatic and command.__ErrorsPath( ).size( ) = 0 then
				settings.errors = std.process.Stdio.pipe
			endif

			' The pipes are after the child, so they are closed before it is ended
			var child = std.process.__Spawn( settings, -1 as Int32, -1 as Int32 )
			var writer = std.process.PipeWriter( )
			var output = std.process.PipeReader( )
			var errors = std.process.PipeReader( )
			if settings.input = std.process.Stdio.pipe then
				writer = child.take_input( )
			endif
			if settings.output = std.process.Stdio.pipe then
				output = child.take_output( )
			endif
			if settings.errors = std.process.Stdio.pipe then
				errors = child.take_errors( )
			endif

			var readers as std.process.PipeReader[]
			readers.append( take( output ) )
			readers.append( take( errors ) )
			var collected as Byte[][]
			collected.resize( 2 )
			std.process.__Exchange( writer, input, readers, collected, command.capture_limit, token )
			result.output = take( collected[0] )
			result.errors = take( collected[1] )
			result.status = child.__Wait( token )
		endwhen
		return result
	endfunction

	' Runs the program to its end, and collects its output and errors.  Its input
	' is empty
	unsafe function run( readonly command as std.process.Command ) as std.process.Result
		return std.process.__Run( command, Byte[0], false, __AddressHandle( 0 ) )
	endfunction

	unsafe function run( readonly command as std.process.Command, readonly input as String ) as std.process.Result
		return std.process.__Run( command, __AsBytes( input.code_units( ) ), true, __AddressHandle( 0 ) )
	endfunction

	unsafe function run( readonly command as std.process.Command, readonly input as Byte[] ) as std.process.Result
		return std.process.__Run( command, input, true, __AddressHandle( 0 ) )
	endfunction

	unsafe function run( readonly command as std.process.Command, readonly token as std.task.Token ) as std.process.Result
		return std.process.__Run( command, Byte[0], false, token.__State( ) )
	endfunction

	unsafe function run( readonly command as std.process.Command, readonly input as String, readonly token as std.task.Token ) as std.process.Result
		return std.process.__Run( command, __AsBytes( input.code_units( ) ), true, token.__State( ) )
	endfunction

	unsafe function run( readonly command as std.process.Command, readonly input as Byte[], readonly token as std.task.Token ) as std.process.Result
		return std.process.__Run( command, input, true, token.__State( ) )
	endfunction

	' For when there is nothing else to set
	unsafe function run( readonly program as String, readonly arguments as String[] ) as std.process.Result
		return std.process.run( std.process.Command( program, arguments ) )
	endfunction

	' Commands, each of whose output is the input of the next, through pipes of
	' the system.  A copyable value that holds nothing of the system's
	class Pipeline
		var commands as std.process.Command[]
		' The most bytes of output and errors together that run collects, or -1
		' for any number.  Those of the commands are not used
		var capture_limit = -1

		function Pipeline( )
		endfunction

		function Pipeline( readonly commands as std.process.Command[] )
			self.commands = commands
		endfunction
	endclass

	' How each command of a pipeline ended, in order, with what run collected
	class PipelineResult
		var statuses as std.process.ExitStatus[]
		var output as Byte[]
		' Those of each command
		var errors as Byte[][]

		' The first command that failed, or -1.  One before the last that
		' SIGPIPE ended did not fail, as the next can be done before it is
		function __Failed( ) as Int64
			for n = 0 to statuses.size( )
				if statuses[n].success( ) then
					continue
				endif
				var signal = statuses[n].signal_number( )
				if n + 1 < statuses.size( ) and signal.has_value( ) then
					if signal.value( ) = 13 as Int32 then
						continue
					endif
				endif
				return n
			next
			return -1
		endfunction

		function success( ) as Boolean
			return __Failed( ) < 0
		endfunction

		function output_text( ) as String
			return std.process.__BytesText( output )
		endfunction

		function errors_text( stage as Int64 ) as String
			return std.process.__BytesText( errors[stage] )
		endfunction

		' Throws std.process.ExitError for the first command that failed
		function check( )
			var stage = __Failed( )
			if stage >= 0 then
				throw std.process.ExitError( statuses[stage], output, errors[stage], stage )
			endif
		endfunction

		function checked( ) as std.process.PipelineResult
			check( )
			return self
		endfunction
	endclass

	' The processes of a pipeline that was started, which can be moved but not
	' copied.  Those that are running when it is destroyed are ended
	class RunningPipeline
		private var children as std.process.Child[]

		function RunningPipeline( )
		endfunction

		unsafe function RunningPipeline( readonly pipeline as std.process.Pipeline )
			var count = pipeline.commands.size( )
			if count = 0 then
				throw std.process.ProcessError( "The pipeline has no commands" )
			endif
			for n = 0 to count
				var command = pipeline.commands[n]
				if n > 0 and ( command.input <> std.process.Stdio.automatic or command.__InputPath( ).size( ) > 0 ) then
					throw std.process.ProcessError( "The input of a command after the first is the pipeline's" )
				endif
				if n + 1 < count and ( command.output <> std.process.Stdio.automatic or command.__OutputPath( ).size( ) > 0 ) then
					throw std.process.ProcessError( "The output of a command before the last is the pipeline's" )
				endif
			next
			' The ends that join them are closed here once both have them
			var previous = std.process.PipeReader( )
			for n = 0 to count
				var reader = std.process.PipeReader( )
				var writer = std.process.PipeWriter( )
				if n + 1 < count then
					var from = 0 as Int32
					var into = 0 as Int32
					std.process.__MakePipe( from, into, 2 )
					reader = std.process.__Reader( from )
					writer = std.process.__Writer( into )
				endif
				var from = -1 as Int32
				if previous.is_open( ) then
					from = previous.__Descriptor( )
				endif
				var into = -1 as Int32
				if writer.is_open( ) then
					into = writer.__Descriptor( )
				endif
				children.append( std.process.__Spawn( pipeline.commands[n], from, into ) )
				previous = reader
			next
		endfunction

		' All are asked to end at once, then each is collected
		unsafe function ~RunningPipeline( )
			for n = 0 to children.size( )
				children[n].__Terminate( )
			next
		endfunction

		' How many commands it has
		function size( ) as Int64
			return children.size( )
		endfunction

		private unsafe function check_started( )
			if children.size( ) = 0 then
				precondition_violation( "there is no pipeline" )
			endif
		endfunction

		unsafe function take_input( ) as std.process.PipeWriter
			check_started( )
			return children[0].take_input( )
		endfunction

		unsafe function take_output( ) as std.process.PipeReader
			check_started( )
			return children[children.size( ) - 1].take_output( )
		endfunction

		unsafe function take_errors( stage as Int64 ) as std.process.PipeReader
			return children[stage].take_errors( )
		endfunction

		' The ends of the other pipes of a command
		unsafe function take_writer( stage as Int64, number as Int64 ) as std.process.PipeWriter
			return children[stage].take_writer( number )
		endfunction

		unsafe function take_reader( stage as Int64, number as Int64 ) as std.process.PipeReader
			return children[stage].take_reader( number )
		endfunction

		private function ended( ) as std.process.PipelineResult
			var result = std.process.PipelineResult( )
			result.errors.resize( children.size( ) )
			return result
		endfunction

		' Waits for all of them.  Closes an input that was not taken
		unsafe function wait( ) as std.process.PipelineResult
			check_started( )
			var result = ended( )
			for n = 0 to children.size( )
				result.statuses.append( children[n].wait( ) )
			next
			return result
		endfunction

		unsafe function wait( readonly token as std.task.Token ) as std.process.PipelineResult
			check_started( )
			var result = ended( )
			for n = 0 to children.size( )
				result.statuses.append( children[n].wait( token ) )
			next
			return result
		endfunction

		' For std.process.run, whose token may be none
		unsafe function __Wait( token as Handle ) as std.process.PipelineResult
			var result = ended( )
			for n = 0 to children.size( )
				result.statuses.append( children[n].__Wait( token ) )
			next
			return result
		endfunction

		private unsafe function by( token as Handle, time as Int64 ) as Optional( of std.process.PipelineResult )
			check_started( )
			for n = 0 to children.size( )
				if not children[n].__By( token, time ) then
					return Optional( of std.process.PipelineResult )( )
				endif
			next
			return std.some( __Wait( token ) )
		endfunction

		unsafe function wait_for( of R, P )( time as std.time.BasicDuration( of R, P ) ) as Optional( of std.process.PipelineResult )
			return by( __AddressHandle( 0 ), __TimeAfter( time.ceil( std.time.Duration ).count( ) ) )
		endfunction

		unsafe function wait_for( of R, P )( time as std.time.BasicDuration( of R, P ), readonly token as std.task.Token ) as Optional( of std.process.PipelineResult )
			return by( token.__State( ), __TimeAfter( time.ceil( std.time.Duration ).count( ) ) )
		endfunction

		' The result, if all have ended
		unsafe function poll( ) as Optional( of std.process.PipelineResult )
			check_started( )
			var all = true
			for n = 0 to children.size( )
				if not children[n].poll( ).has_value( ) then
					all = false
				endif
			next
			if not all then
				return Optional( of std.process.PipelineResult )( )
			endif
			return std.some( __Wait( __AddressHandle( 0 ) ) )
		endfunction

		' To each that has not been collected
		unsafe function send( signal as std.signal.Signal )
			check_started( )
			for n = 0 to children.size( )
				if not children[n].__HasEnded( ) then
					children[n].send( signal )
				endif
			next
		endfunction

		unsafe function terminate( )
			check_started( )
			for n = 0 to children.size( )
				if not children[n].__HasEnded( ) then
					children[n].terminate( )
				endif
			next
		endfunction

		unsafe function kill( )
			check_started( )
			for n = 0 to children.size( )
				if not children[n].__HasEnded( ) then
					children[n].kill( )
				endif
			next
		endfunction

		' Lets them run on, and there is then no pipeline here
		unsafe function detach( )
			check_started( )
			for n = 0 to children.size( )
				children[n].detach( )
			next
			children = std.process.Child[0]
		endfunction
	endclass

	' Starts each command, and does not wait for them
	unsafe function start( readonly pipeline as std.process.Pipeline ) as std.process.RunningPipeline
		return std.process.RunningPipeline( pipeline )
	endfunction

	unsafe function __RunPipeline( readonly pipeline as std.process.Pipeline, readonly input as Byte[], has_input as Boolean, token as Handle ) as std.process.PipelineResult
		var result = std.process.PipelineResult( )
		when std.target.os = "windows" then
			throw std.process.ProcessError( "Starting processes is not supported on Windows yet" )
		else
			if __TokenIsCancelled( __CurrentToken( ) ) or __TokenIsCancelled( token ) then
				throw std.task.CancelledError( )
			endif
			var settings = pipeline
			var count = settings.commands.size( )
			if count = 0 then
				throw std.process.ProcessError( "The pipeline has no commands" )
			endif
			if has_input and ( settings.commands[0].__InputPath( ).size( ) > 0 or ( settings.commands[0].input <> std.process.Stdio.automatic and settings.commands[0].input <> std.process.Stdio.pipe ) ) then
				throw std.process.ProcessError( "The input is given in two ways" )
			endif
			if settings.commands[0].input = std.process.Stdio.automatic and settings.commands[0].__InputPath( ).size( ) = 0 then
				settings.commands[0].input = std.process.Stdio.pipe
			endif
			var last = count - 1
			if settings.commands[last].output = std.process.Stdio.automatic and settings.commands[last].__OutputPath( ).size( ) = 0 then
				settings.commands[last].output = std.process.Stdio.pipe
			endif
			for n = 0 to count
				if settings.commands[n].errors = std.process.Stdio.automatic and settings.commands[n].__ErrorsPath( ).size( ) = 0 then
					settings.commands[n].errors = std.process.Stdio.pipe
				endif
			next

			for n = 0 to count
				if settings.commands[n].__PipeNumbers( ).size( ) > 0 then
					throw std.process.ProcessError( "run has nothing for the other end of a passed pipe: use start" )
				endif
			next

			' The pipes are after the processes, so they are closed before those
			' are ended
			var running = std.process.RunningPipeline( settings )
			var writer = std.process.PipeWriter( )
			if settings.commands[0].input = std.process.Stdio.pipe then
				writer = running.take_input( )
			endif
			' The output, then the errors of each
			var readers as std.process.PipeReader[]
			if settings.commands[last].output = std.process.Stdio.pipe then
				readers.append( running.take_output( ) )
			else
				readers.append( std.process.PipeReader( ) )
			endif
			for n = 0 to count
				if settings.commands[n].errors = std.process.Stdio.pipe then
					readers.append( running.take_errors( n ) )
				else
					readers.append( std.process.PipeReader( ) )
				endif
			next
			var collected as Byte[][]
			collected.resize( count + 1 )
			std.process.__Exchange( writer, input, readers, collected, pipeline.capture_limit, token )
			result = running.__Wait( token )
			result.output = take( collected[0] )
			for n = 0 to count
				result.errors[n] = take( collected[n + 1] )
			next
		endwhen
		return result
	endfunction

	' Runs the pipeline to its end.  Its input is empty
	unsafe function run( readonly pipeline as std.process.Pipeline ) as std.process.PipelineResult
		return std.process.__RunPipeline( pipeline, Byte[0], false, __AddressHandle( 0 ) )
	endfunction

	unsafe function run( readonly pipeline as std.process.Pipeline, readonly input as String ) as std.process.PipelineResult
		return std.process.__RunPipeline( pipeline, __AsBytes( input.code_units( ) ), true, __AddressHandle( 0 ) )
	endfunction

	unsafe function run( readonly pipeline as std.process.Pipeline, readonly input as Byte[] ) as std.process.PipelineResult
		return std.process.__RunPipeline( pipeline, input, true, __AddressHandle( 0 ) )
	endfunction

	unsafe function run( readonly pipeline as std.process.Pipeline, readonly token as std.task.Token ) as std.process.PipelineResult
		return std.process.__RunPipeline( pipeline, Byte[0], false, token.__State( ) )
	endfunction

	unsafe function run( readonly pipeline as std.process.Pipeline, readonly input as String, readonly token as std.task.Token ) as std.process.PipelineResult
		return std.process.__RunPipeline( pipeline, __AsBytes( input.code_units( ) ), true, token.__State( ) )
	endfunction

	unsafe function run( readonly pipeline as std.process.Pipeline, readonly input as Byte[], readonly token as std.task.Token ) as std.process.PipelineResult
		return std.process.__RunPipeline( pipeline, input, true, token.__State( ) )
	endfunction
endnamespace

' Isolated tasks: a function that runs in this program started again, so that
' what it does cannot harm this one.  The arguments are sent to it on
' descriptor 3, and its result or error comes back on descriptor 4

' So that an error of this library can come back from an isolated task
customize std.Binary( of std.process.ProcessError )
	function write( out as std.binary.Writer mutable, readonly value as std.process.ProcessError )
		var text = value.message( )
		var code = value.code
		out.write( text )
		out.write( code )
	endfunction

	function read( from as std.binary.Reader mutable ) as std.process.ProcessError
		var text = from.read( String )
		return std.process.ProcessError( text, from.read( Int32 ) )
	endfunction
endcustomize

namespace std.process

	' The error of an isolated task that did not answer: it crashed, or was ended
	class IsolatedError
		var text = ""

		function IsolatedError( )
		endfunction

		function IsolatedError( readonly text as String )
			self.text = text
		endfunction

		operator as String
			return text
		endoperator
	endclass

	' What an isolated task gets besides its arguments
	class Isolation
		private var numbers as Int64[]
		private var descriptors as Int32[]

		function Isolation( )
		endfunction

		' The task gets a descriptor of this program at number, which is from 5
		' to 1023.  Both then use the same file or socket, including its position
		function pass_descriptor( descriptor as Int32, number as Int64 )
			if number < 5 or number > 1023 then
				throw std.process.ProcessError( "The number of a passed descriptor is from 5 to 1023, not " + number as String )
			endif
			if numbers.contains( number ) then
				throw std.process.ProcessError( "Two descriptors are passed as " + number as String )
			endif
			if descriptor < 0 as Int32 then
				throw std.process.ProcessError( "There is no descriptor to pass" )
			endif
			numbers.append( number )
			descriptors.append( descriptor )
		endfunction

		function __Numbers( ) as Int64[]
			return numbers
		endfunction

		function __Descriptors( ) as Int32[]
			return descriptors
		endfunction
	endclass

	' The copies of the passed descriptors that a task has until it starts
	class __HeldDescriptors
		private var numbers as Int64[]
		' Each plus one
		private var held as Int32[]

		function __HeldDescriptors( )
		endfunction

		unsafe function ~__HeldDescriptors( )
			when std.target.os <> "windows" then
				foreach fd in held
					_ = std.platform.posix.close( fd - ( 1 as Int32 ) )
				next
			endwhen
		endfunction

		unsafe function hold( number as Int64, fd as Int32 )
			var copy = std.process.__Duplicate( fd, 5 as Int32 )
			numbers.append( number )
			held.append( copy + ( 1 as Int32 ) )
		endfunction

		function share( command as std.process.Command mutable )
			for n = 0 to held.size( )
				command.__Share( numbers[n], held[n] - ( 1 as Int32 ) )
			next
		endfunction
	endclass

	' A list of types, as the parameters of the function that gets the arguments
	class __NoTypes
	endclass

	class __Cons( of H, T )
		alias Head = H
		alias Tail = T
	endclass

	' What an entry gives, which no other task does
	class __Served
	endclass

	function __TypeList( readonly ...args )
		when args.size( ) = 0 then
			var none as std.process.__NoTypes
			return none
		else
			return std.process.__ConsList( ...args )
		endwhen
	endfunction

	function __ConsList( readonly first, readonly ...rest )
		alias R = std.refl.typeof( std.process.__TypeList( ...rest ) )
		var cell as std.process.__Cons( of std.refl.typeof( first ), R )
		return cell
	endfunction

	declare function __IsolatedTarget intrinsic "isolated_target" ( work )

	declare function __IsolatedEntry intrinsic "isolated_entry" ( serve ) as Int64

	declare function __IsolatedRun intrinsic "isolated_run" ( number as Int64 )

	declare function __IsolatedThrow intrinsic "isolated_throw" ( serve, id as UInt64, reply as Byte[] )

	' Before Main: a program started by isolate runs its entry and ends here
	unsafe function __StartIsolated( count as Int32, arguments as Handle )
		when std.target.os <> "windows" then
			if count <> 2 as Int32 then
				return
			endif
			var held as Handle[]
			std.copy_from_handle( arguments, 2, held )
			if __TextAt( held[0] ) <> "basically-isolated" then
				return
			endif
			' Anyone can start a program this way, which would give one with more
			' rights than they have a function to call
			if std.platform.posix.getuid( ) <> std.platform.posix.geteuid( ) or std.platform.posix.getgid( ) <> std.platform.posix.getegid( ) then
				std.platform.posix.exit_process( 126 as Int32 )
			endif
			var number = 0
			foreach unit in __TextAt( held[1] ).code_units( )
				number = number * 10 + ( unit as Int64 - 48 )
			next
			try
				std.process.__Claim( 3, false )
				std.process.__Claim( 4, true )
			catch( _ )
				std.platform.posix.exit_process( 126 as Int32 )
			endtry
			' A program that ends does not wait for tasks that std.task.timeout gave
			' up on, which would leave this one running with nothing to end it
			when std.target.os = "linux" then
				' PR_SET_PDEATHSIG and SIGKILL
				_ = std.platform.posix.process_option( 1 as Int32, 9 )
			endwhen
			std.process.__IsolatedRun( number )
			std.platform.posix.exit_program( 0 as Int32 )
		endwhen
	endfunction

	unsafe function __Reply( readonly bytes as Byte[] )
		var replies = std.process.__Writer( 4 as Int32 )
		replies.write_bytes( bytes )
	endfunction

	unsafe function __Serve( Work as Type const, List as Type const ) as std.process.__Served
		var requests = std.process.__Reader( 3 as Int32 )
		var limits as std.binary.Limits
		var from = std.binary.Reader( requests.read_bytes( ), limits )
		std.process.__Invoke( Work, List, from )
		var served as std.process.__Served
		return served
	endfunction

	' Decodes the arguments that List has left, and then calls
	unsafe function __Invoke( Work as Type const, List as Type const, from as std.binary.Reader mutable, readonly ...values )
		when List is std.process.__NoTypes then
			from.__finish( )
			var work as Work
			var out = std.binary.Writer( )
			out.write( 0 as UInt8 )
			out.write( work( ...values ) )
			std.process.__Reply( out.__finish( ) )
		else
			alias T = List.Head
			alias Rest = List.Tail
			var value = from.read( T )
			std.process.__Invoke( Work, Rest, from, ...values, value )
		endwhen
	endfunction

	function __EntryFunction( Work as Type const, List as Type const )
		return function( ) as std.process.__Served std.process.__Serve( Work, List )
	endfunction

	' What an entry does with an error of its function.  The compiler makes one
	' for each type that it can throw
	unsafe function __SendError( readonly error )
		alias T = std.refl.typeof( error )
		when std.binary.__can( T, true ) then
			try
				var out = std.binary.Writer( )
				out.write( 1 as UInt8 )
				out.write( std.binary.__TypeId( T ) )
				out.write( error )
				std.process.__Reply( out.__finish( ) )
			catch( _ )
				' The task that waits sees that there was no answer
			endtry
		else
			const refused = std.binary.__require( T, true )
		endwhen
	endfunction

	' Throws the error in the reply, if it is of the type of example's elements
	function __Rethrow( readonly example, id as UInt64, readonly reply as Byte[] )
		alias T = std.refl.typeof( example[0] )
		when std.binary.__can( T, false ) then
			if id = std.binary.__TypeId( T ) then
				var limits as std.binary.Limits
				var from = std.binary.Reader( reply, limits )
				_ = from.read( UInt8 )
				_ = from.read( UInt64 )
				var error = from.read( T )
				from.__finish( )
				throw error
			endif
		else
			const refused = std.binary.__require( T, false )
		endwhen
	endfunction

	' The path of this program
	unsafe function __ThisProgram( ) as String
		when std.target.os = "macos" then
			var units as Char8[]
			units.resize( 4096 )
			var size = 4096 as UInt32
			if std.platform.posix.executable_path( units, size ) <> 0 as Int32 then
				throw std.process.IsolatedError( "Cannot find this program" )
			endif
			return __TextAt( std.sys.handle_of( units ) )
		else
			' Read by posix_spawn in the child, while it is still this program
			return "/proc/self/exe"
		endwhen
	endfunction

	unsafe function __RunIsolated( R as Type const, Serve as Type const, number as Int64, readonly request as Byte[], readonly held as std.process.__HeldDescriptors ) as R
		var command = std.process.Command( std.process.__ThisProgram( ) )
		command.__Show( "basically-isolated" )
		command.arguments = { number as String }
		command.input = std.process.Stdio.discard
		' One that this program does not have is not left for the task to use
		if std.platform.posix.fcntl( 1 as Int32, 1 as Int32, 0 as Int32 ) < 0 as Int32 then
			command.output = std.process.Stdio.discard
		endif
		if std.platform.posix.fcntl( 2 as Int32, 1 as Int32, 0 as Int32 ) < 0 as Int32 then
			command.errors = std.process.Stdio.discard
		endif
		command.pipe_to_child( 3 )
		command.pipe_from_child( 4 )
		held.share( command )
		var child = std.process.start( command )
		var requests = child.take_writer( 3 )
		var replies = child.take_reader( 4 )
		try
			requests.write_bytes( request )
		catch( _ as std.process.ProcessError )
			' It ended before reading them, which its status says
		endtry
		requests.close( )
		var reply = replies.read_bytes( )
		var status = child.wait( )
		if reply.size( ) = 0 or not status.success( ) then
			var how = "it did not answer"
			if status.code( ).has_value( ) then
				how = "it exited with code " + status.code( ).value( ) as String
			elseif status.signal_number( ).has_value( ) then
				how = "signal " + status.signal_number( ).value( ) as String + " ended it"
			endif
			throw std.process.IsolatedError( "The isolated task failed: " + how )
		endif
		var limits as std.binary.Limits
		var from = std.binary.Reader( reply, limits )
		var kind = from.read( UInt8 )
		if kind = 0 as UInt8 then
			var result = from.read( R )
			from.__finish( )
			return result
		endif
		var id = from.read( UInt64 )
		var serve as Serve
		std.process.__IsolatedThrow( serve, id, reply )
		throw std.binary.DecodeError( "the isolated task threw an error of an unknown type" )
	endfunction

	' A compile error, when a CONST is given its result
	function __Refuse( readonly why as String ) as Boolean
		std.compile_error( why )
		return true
	endfunction

	unsafe function __Isolate( readonly options as std.process.Isolation, work, readonly ...args )
		alias Work = std.refl.typeof( work )
		' Only one thing is compiled after a refusal, so that it is the error
		when std.target.os = "windows" then
			const refused = std.process.__Refuse( "std.process.isolate is not supported on Windows yet" )
		elsewhen std.refl.is_instantiation_of( Work, std.Function ) then
			const refused = std.process.__Refuse( "std.process.isolate needs a function by name, or a lambda with no captures, not a std.Function" )
		else
			std.process.__IsolatedTarget( work )
			var out = std.binary.Writer( )
			std.process.__WriteAll( out, ...args )
			var request = out.__finish( )

			var held = std.process.__HeldDescriptors( )
			var numbers = options.__Numbers( )
			var descriptors = options.__Descriptors( )
			for n = 0 to numbers.size( )
				held.hold( numbers[n], descriptors[n] )
			next

			alias R = std.refl.typeof( work( ...args ) )
			alias List = std.refl.typeof( std.process.__TypeList( ...args ) )
			var serve = std.process.__EntryFunction( Work, List )
			alias Serve = std.refl.typeof( serve )
			var number = std.process.__IsolatedEntry( serve )
			return std.task.run( std.process.__Waiting( R, Serve, number, request, held ) )
		endwhen
	endfunction

	' What the task in this program does.  A lambda can use type parameters
	unsafe function __Waiting( R as Type const, Serve as Type const, number as Int64, readonly request as Byte[], readonly held as std.process.__HeldDescriptors )
		return function( ) as R std.process.__RunIsolated( R, Serve, number, request, held )
	endfunction

	function __WriteAll( out as std.binary.Writer mutable, readonly ...args )
		when args.size( ) > 0 then
			std.process.__WriteFirst( out, ...args )
		endwhen
	endfunction

	function __WriteFirst( out as std.binary.Writer mutable, readonly first, readonly ...rest )
		out.write( first )
		std.process.__WriteAll( out, ...rest )
	endfunction

	' A task that calls work with args in this program started again.  work is a
	' function, or a lambda with no captures
	unsafe function isolate( work, readonly ...args )
		var options = std.process.Isolation( )
		return std.process.__Isolate( options, work, ...args )
	endfunction

	unsafe function isolate( readonly options as std.process.Isolation, work, readonly ...args )
		return std.process.__Isolate( options, work, ...args )
	endfunction

endnamespace

customize std.Binary( of std.process.IsolatedError )
	function write( out as std.binary.Writer mutable, readonly value as std.process.IsolatedError )
		out.write( value.text )
	endfunction

	function read( from as std.binary.Reader mutable ) as std.process.IsolatedError
		return std.process.IsolatedError( from.read( String ) )
	endfunction
endcustomize

namespace std.platform.posix

	declare function getuid lib "c" ( ) as UInt32
	declare function geteuid lib "c" ( ) as UInt32
	declare function getgid lib "c" ( ) as UInt32
	declare function getegid lib "c" ( ) as UInt32
	' Ends at once, and after what C does as a program ends
	declare function exit_process lib "c" alias "_exit" ( status as Int32 )
	declare function exit_program lib "c" alias "exit" ( status as Int32 )
	declare function process_option lib "c" alias "prctl" ( option as Int32, value as Int64 ) as Int32
	' macOS
	declare function executable_path lib "c" alias "_NSGetExecutablePath" ( units as Char8[] mutable, size as UInt32 mutable ) as Int32

endnamespace

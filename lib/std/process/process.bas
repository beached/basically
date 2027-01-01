' import std.process: other programs, started with arguments that are passed as
' they are, with no shell.  Linux and macOS

import std.signal
import std.task
import std.task_runtime
import std.time

' The descriptor that the reaper of detached processes reads, plus one, or 0
declare function __ProcessReaperWord intrinsic "global_slot" ( ) as Handle

namespace std.platform.posix
	' A posix_spawn_file_actions_t and a posix_spawnattr_t are passed as memory
	' of 512 bytes, which is more than either takes
	declare function posix_spawn lib "c" ( pid as Int32 mutable, path as std.CString, actions as Handle, attributes as Handle, arguments as Int64[], environment as Handle ) as Int32
	declare function posix_spawn_file_actions_init lib "c" ( actions as Handle ) as Int32
	declare function posix_spawn_file_actions_destroy lib "c" ( actions as Handle ) as Int32
	declare function posix_spawn_file_actions_adddup2 lib "c" ( actions as Handle, from as Int32, into as Int32 ) as Int32
	declare function posix_spawn_file_actions_addopen lib "c" ( actions as Handle, fd as Int32, path as std.CString, flags as Int32, mode as UInt32 ) as Int32
	declare function posix_spawn_file_actions_addchdir_np lib "c" ( actions as Handle, path as std.CString ) as Int32
	' glibc 2.34
	declare function posix_spawn_file_actions_addclosefrom_np lib "c" ( actions as Handle, from as Int32 ) as Int32
	' macOS
	declare function posix_spawn_file_actions_addinherit_np lib "c" ( actions as Handle, fd as Int32 ) as Int32
	declare function posix_spawnattr_init lib "c" ( attributes as Handle ) as Int32
	declare function posix_spawnattr_destroy lib "c" ( attributes as Handle ) as Int32
	declare function posix_spawnattr_setflags lib "c" ( attributes as Handle, flags as Int16 ) as Int32
	declare function posix_spawnattr_setsigmask lib "c" ( attributes as Handle, mask as Handle ) as Int32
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

	' What a standard stream of a child is
	enum Stdio
		automatic
		inherit
		discard
		merge
	endenum

	' What to run.  It is a value, and holds nothing of the system's
	class Command
		var program = ""
		var arguments as String[]
		' The directory it starts in.  Empty is this program's
		var directory = ""
		var input = std.process.Stdio.automatic
		var output = std.process.Stdio.automatic
		var errors = std.process.Stdio.automatic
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

		' Waits for it to end.  Asking again gives the same
		unsafe function wait( ) as std.process.ExitStatus
			_ = wait_until( __AddressHandle( 0 ), __Never )
			return status
		endfunction

		' Cancelling stops the wait, not the process
		unsafe function wait( readonly token as std.task.Token ) as std.process.ExitStatus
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
	unsafe function __AddStream( actions as Handle, fd as Int32, stdio as std.process.Stdio, readonly path as String, appends as Boolean )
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

	unsafe function __Spawn( readonly command as std.process.Command ) as std.process.Child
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
			std.process.__AddText( argument_units, argument_starts, command.program )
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
			std.process.__AddStream( actions, 0 as Int32, command.input, command.__InputPath( ), false )
			std.process.__AddStream( actions, 1 as Int32, command.output, command.__OutputPath( ), command.__Appends( 1 ) )
			std.process.__AddStream( actions, 2 as Int32, command.errors, command.__ErrorsPath( ), command.__Appends( 2 ) )

			' After the redirections, whose relative paths are from this program's
			' directory
			if command.directory.size( ) > 0 then
				var result = std.platform.posix.posix_spawn_file_actions_addchdir_np( actions, command.directory )
				if result <> 0 as Int32 then
					throw std.process.ProcessError( "Cannot set the directory: " + std.platform.posix.error_text( result ), result )
				endif
			endif

			' POSIX_SPAWN_SETSIGMASK: no signal is blocked in the child
			var flags = 8 as Int16
			var mask_memory as Int64[const 16]
			var mask = std.sys.handle_to( mask_memory )
			_ = std.platform.posix.sigemptyset( mask )
			_ = std.platform.posix.posix_spawnattr_setsigmask( attributes, mask )
			when std.target.os = "macos" then
				' POSIX_SPAWN_CLOEXEC_DEFAULT
				flags = flags | 16384 as Int16
			else
				_ = std.platform.posix.posix_spawn_file_actions_addclosefrom_np( actions, 3 as Int32 )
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
			return std.process.Child( pid, __ProcessDescriptor( pid ) )
		endwhen
	endfunction

	' Starts the program, and does not wait for it
	unsafe function start( readonly command as std.process.Command ) as std.process.Child
		return std.process.__Spawn( command )
	endfunction
endnamespace

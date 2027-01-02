' PROVIDES: std.fs.entries std.fs.DirectoryRange std.fs.DirectoryEntry
' ----------------------------------------------------------------------------
' The names in a directory
' ----------------------------------------------------------------------------
' One at a time, in the order the system has them.  Linux only

namespace std.fs
	class DirectoryEntry
		' Empty only in a DirectoryEntry that was never given a name, which is
		' never handed out
		private var held_name as std.Optional( of std.fs.PathName )
		private var held_hint as std.Optional( of std.fs.FileType )

		function DirectoryEntry( readonly entry_name as std.fs.PathName, readonly hint as std.Optional( of std.fs.FileType ) )
			held_name = std.Optional( of std.fs.PathName )( entry_name )
			held_hint = hint
		endfunction

		' The name alone, without the directory's
		function name( ) as std.fs.PathName
			return held_name.value( )
		endfunction

		' What the directory says it is, which not every file system does.  A
		' symbolic link is one, whatever it names
		function type_hint( ) as std.Optional( of std.fs.FileType )
			return held_hint
		endfunction
	endclass
endnamespace

namespace std.fs.private
	enum ListState
		' The next has_more reads
		need_entry
		' An entry is read and not yet given
		ready
		exhausted
		failed
		closed
	endenum
endnamespace

namespace std.fs
	' What entries gives, for foreach.  It holds the directory open until the
	' last name is read, it is closed, or it ends
	class DirectoryRange
		private var directory as Handle
		private var state = std.fs.private.ListState.closed
		' For messages
		private var shown = ""
		private var held as std.Optional( of std.fs.DirectoryEntry )
		' The errno of what failed
		private var failure = 0 as Int32

		function DirectoryRange( )
		endfunction

		unsafe function ~DirectoryRange( )
			release( )
		endfunction

		' For entries, on a range that is not open
		unsafe function __Open( readonly path as std.fs.Path )
			shown = path.to_display_string( )
			when std.target.os = "linux" then
				var native = path.__Native( )
				directory = std.platform.linux.opendir( native )
				if std.is_null( directory ) then
					__FileFailed( std.fs.FileSystemOperation.list, shown )
				endif
				state = std.fs.private.ListState.need_entry
			else
				throw std.fs.FileSystemError( std.fs.FileSystemErrorKind.unsupported_operation, std.fs.FileSystemOperation.list, shown, 0 as UInt64, std.fs.ErrorDomain.errno, "Cannot list " + shown + ": not supported here yet" )
			endwhen
		endfunction

		private unsafe function release( )
			if not std.is_null( directory ) then
				_ = std.platform.posix.closedir( take( directory ) )
			endif
		endfunction

		' Whether there is another name, which it reads.  Reading can fail and
		' throw, and then does so each time after
		unsafe function has_more( ) as Boolean
			switch state
			case std.fs.private.ListState.need_entry
				return read_entry( )
			case std.fs.private.ListState.ready
				return true
			case std.fs.private.ListState.exhausted
				return false
			case std.fs.private.ListState.failed
				__FileFailedCode( std.fs.FileSystemOperation.list, shown, failure )
			case std.fs.private.ListState.closed
				precondition_violation( "the directory listing is closed" )
			endswitch
			return false
		endfunction

		' The next name.  Asking when there is none is a precondition violation
		unsafe function pull( ) as std.fs.DirectoryEntry
			if not has_more( ) then
				precondition_violation( "there is no entry left in the directory" )
			endif
			state = std.fs.private.ListState.need_entry
			return held.value( )
		endfunction

		' Can be called again.  has_more and pull cannot be called after
		unsafe function close( )
			release( )
			state = std.fs.private.ListState.closed
		endfunction

		private unsafe function read_entry( ) as Boolean
			when std.target.os = "linux" then
				loop
					var bytes as Byte[]
					var kind = 0 as Int32
					std.sys.store( std.platform.linux.errno_address( ), 0 as Int32 )
					if not std.platform.linux.next_entry( directory, bytes, kind ) then
						var code = __Errno( )
						if code <> 0 as Int32 then
							state = std.fs.private.ListState.failed
							failure = code
							__FileFailedCode( std.fs.FileSystemOperation.list, shown, code )
						endif
						state = std.fs.private.ListState.exhausted
						release( )
						return false
					endif
					' . and ..
					var dot = 46 as UInt8
					if bytes[0] as UInt8 = dot and ( bytes.size( ) = 1 or ( bytes.size( ) = 2 and bytes[1] as UInt8 = dot ) ) then
						continue
					endif
					var hint as std.Optional( of std.fs.FileType )
					' DT_UNKNOWN is 0.  The others are the type bits of a mode
					if kind <> 0 as Int32 then
						hint = std.Optional( of std.fs.FileType )( std.fs.private.type_of_kind( kind ) )
					endif
					held = std.Optional( of std.fs.DirectoryEntry )( std.fs.DirectoryEntry( std.fs.PathName( std.CString( bytes ) ), hint ) )
					state = std.fs.private.ListState.ready
					return true
				endloop
			else
				' Nothing is open elsewhere
				return false
			endwhen
		endfunction
	endclass

	' The names in the directory of path, without . and ..
	function entries( readonly path ) as std.fs.DirectoryRange where std.fs.private.is_path_like( std.refl.typeof( path ) )
		var result as std.fs.DirectoryRange
		result.__Open( std.fs.Path( path ) )
		return result
	endfunction
endnamespace

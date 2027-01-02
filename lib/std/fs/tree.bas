' PROVIDES: std.fs.copy_file std.fs.copy_tree std.fs.move std.fs.CopyOptions
' ----------------------------------------------------------------------------
' Copies and moves
' ----------------------------------------------------------------------------
' Unlike the rest of std.fs, each of these is many calls of the system, so it
' can fail with part of it done.  Linux only

namespace std.fs
	class CopyOptions
		' Writes over the files that are there, and copies into directories that
		' are there
		var overwrite = false
	endclass
endnamespace

namespace std.fs.private
	unsafe function fail_copy( kind as std.fs.FileSystemErrorKind, readonly source as std.fs.Path, readonly why as String )
		throw std.fs.FileSystemError( kind, std.fs.FileSystemOperation.copy, source.to_display_string( ), 0 as UInt64, std.fs.ErrorDomain.errno, "Cannot copy " + source.to_display_string( ) + ": " + why )
	endfunction

	' A new file with the permissions, less what the umask takes away.  Gives -1
	' when the name is taken
	unsafe function create_for_copy( readonly path as std.fs.Path, mode as Int32 ) as Int32
		when std.target.os = "linux" then
			var native = path.__Native( )
			var flags = __NativeOpenFlags( 1 as Int32, true, true, false, false, false )
			var fd = 0 as Int32
			when std.target.arch = "arm" or std.target.arch = "armeb" or std.target.arch = "thumb" or std.target.arch = "thumbeb" or std.target.arch = "i386" or std.target.arch = "mips" or std.target.arch = "mipsel" or std.target.arch = "powerpc" or std.target.arch = "powerpcle" or std.target.arch = "sparc" then
				fd = std.platform.linux.open64( native, flags, mode )
			else
				fd = std.platform.posix.open_mode( native, flags, mode )
			endwhen
			if fd < 0 as Int32 then
				var code = __Errno( )
				' EEXIST
				if code <> 17 as Int32 then
					__FileFailedCode( std.fs.FileSystemOperation.copy, path.to_display_string( ), code )
				endif
				return -1 as Int32
			endif
			return fd
		else
			std.fs.private.unsupported( std.fs.FileSystemOperation.copy, path.to_display_string( ) )
			return -1 as Int32
		endwhen
	endfunction

	unsafe function copy_bytes( source as std.io.File mutable, fd as Int32, readonly name as std.fs.Path )
		var target as std.io.File
		target.__Adopt( fd, false )
		target.__SetPath( name.to_display_string( ) )
		var buffer as Byte[]
		buffer.resize( 65536 )
		loop
			var count = source.read_some( buffer )
			if count = 0 then
				break
			endif
			if count = buffer.size( ) then
				target.write_bytes( buffer )
			else
				var part = buffer.slice( 0, count )
				target.write_bytes( part )
			endif
		endloop
		target.close( )
	endfunction

	' One file.  When overwriting it is written under another name and renamed,
	' so the destination is the old or the new, and never part of one
	unsafe function copy_one( readonly source as std.fs.Path, readonly destination as std.fs.Path, overwrite as Boolean )
		' Asked first, as opening a pipe would wait for its other end
		if std.fs.get_info( source ).type <> std.fs.FileType.regular_file then
			var kind = std.fs.FileSystemErrorKind.unsupported_operation
			if std.fs.is_directory( source ) then
				kind = std.fs.FileSystemErrorKind.is_directory
			endif
			std.fs.private.fail_copy( kind, source, "it is not a file" )
		endif
		var input = std.io.open_read( source )
		var mode = std.fs.get_info( input ).permissions.value( ).mode & 511 as Int32

		var target = destination
		var fd = -1 as Int32
		if overwrite then
			var number = 0
			while fd < 0 as Int32
				target = destination.parent( ).join( ".basically-copy-" + std.platform.posix.getpid( ) as String + "-" + number as String )
				fd = std.fs.private.create_for_copy( target, mode )
				number = number + 1
			wend
		else
			fd = std.fs.private.create_for_copy( target, mode )
			if fd < 0 as Int32 then
				std.fs.private.fail_pair( std.fs.FileSystemOperation.copy, source.to_display_string( ), destination.to_display_string( ), 17 as Int32, "Cannot copy " + source.to_display_string( ) + " to " + destination.to_display_string( ) )
			endif
		endif

		try
			std.fs.private.copy_bytes( input, fd, target )
			if overwrite then
				std.fs.replace( target, destination )
			endif
		catch( e as std.fs.FileSystemError )
			_ = std.fs.remove_file_if_exists( target )
			throw e
		endtry
	endfunction

	' What is in the directory source, into the directory destination
	unsafe function copy_contents( readonly source as std.fs.Path, readonly destination as std.fs.Path, overwrite as Boolean )
		var names as std.fs.PathName[]
		foreach entry in std.fs.entries( source )
			names.append( entry.name( ) )
		next
		foreach name in names
			var from = source.join( name )
			var into = destination.join( name )
			var info = std.fs.get_info( from, std.fs.LinkPolicy.no_follow )
			if info.type = std.fs.FileType.directory then
				std.fs.private.copy_directory( from, into, info, overwrite )
			elseif info.type = std.fs.FileType.symbolic_link then
				if overwrite and ( std.fs.is_symbolic_link( into ) or std.fs.is_file( into ) ) then
					std.fs.remove_file( into )
				endif
				std.fs.create_symbolic_link( std.fs.read_link( from ), into )
			elseif info.type = std.fs.FileType.regular_file then
				std.fs.private.copy_one( from, into, overwrite )
			else
				std.fs.private.fail_copy( std.fs.FileSystemErrorKind.unsupported_operation, from, "it is not a file, a directory or a link" )
			endif
		next
	endfunction

	' Makes destination for a copy of a directory.  It has the permissions of
	' the source, and its owner can always fill it.  When overwriting, one that
	' is there is used; a link to one only when links is follow, as one inside
	' the destination could lead anywhere
	unsafe function make_for_copy( readonly destination as std.fs.Path, readonly info as std.fs.FileInfo, overwrite as Boolean, links as std.fs.LinkPolicy )
		when std.target.os = "linux" then
			var native = destination.__Native( )
			var mode = info.permissions.value( ).mode & 511 as Int32 | 448 as Int32
			if std.fs.private.make_directory( native, mode ) <> 0 as Int32 then
				var code = __Errno( )
				' EEXIST
				var usable = code = 17 as Int32 and overwrite
				if usable then
					var there = std.fs.try_get_info( destination, links )
					usable = there.has_value( ) and there.value( ).type = std.fs.FileType.directory
				endif
				if not usable then
					__FileFailedCode( std.fs.FileSystemOperation.copy, destination.to_display_string( ), code )
				endif
			endif
		else
			std.fs.private.unsupported( std.fs.FileSystemOperation.copy, destination.to_display_string( ) )
		endwhen
	endfunction

	unsafe function copy_directory( readonly source as std.fs.Path, readonly destination as std.fs.Path, readonly info as std.fs.FileInfo, overwrite as Boolean )
		std.fs.private.make_for_copy( destination, info, overwrite, std.fs.LinkPolicy.no_follow )
		std.fs.private.copy_contents( source, destination, overwrite )
	endfunction

	unsafe function copy_all( readonly source as std.fs.Path, readonly destination as std.fs.Path, overwrite as Boolean )
		var info = std.fs.get_info( source )
		if info.type <> std.fs.FileType.directory then
			std.fs.private.fail_copy( std.fs.FileSystemErrorKind.not_directory, source, "it is not a directory" )
		endif
		var there = std.fs.exists( destination )
		' The destination named may be a link to a directory
		std.fs.private.make_for_copy( destination, info, overwrite, std.fs.LinkPolicy.follow )
		' A copy into itself would never end.  Found out with the directory made,
		' so that links on the way are followed
		var outer = std.fs.resolve_existing( source )
		var inner = std.fs.resolve_existing( destination )
		if inner = outer or std.fs.private.is_under( inner, outer ) then
			if not there then
				std.fs.remove_directory( destination )
			endif
			std.fs.private.fail_copy( std.fs.FileSystemErrorKind.invalid_path, source, "the destination is inside it" )
		endif
		std.fs.private.copy_contents( source, destination, overwrite )
	endfunction

	' A rename, and between file systems a copy and then a removal, which a
	' directory is not given
	unsafe function move_all( readonly source as std.fs.Path, readonly destination as std.fs.Path )
		try
			std.fs.rename( source, destination )
			return
		catch( e as std.fs.FileSystemError )
			if e.kind <> std.fs.FileSystemErrorKind.cross_device then
				throw e
			endif
			var type = std.fs.get_info( source, std.fs.LinkPolicy.no_follow ).type
			if type <> std.fs.FileType.symbolic_link and type <> std.fs.FileType.regular_file then
				throw e
			endif
		endtry

		if std.fs.is_symbolic_link( source ) then
			std.fs.create_symbolic_link( std.fs.read_link( source ), destination )
		else
			std.fs.private.copy_one( source, destination, false )
		endif
		std.fs.remove_file( source )
	endfunction
endnamespace

namespace std.fs
	' Copies a file's bytes and permissions.  A symbolic link is followed
	function copy_file( readonly source, readonly destination ) where std.fs.private.is_path_like( std.refl.typeof( source ) ) and std.fs.private.is_path_like( std.refl.typeof( destination ) )
		std.fs.private.copy_one( std.fs.Path( source ), std.fs.Path( destination ), false )
	endfunction

	function copy_file( readonly source, readonly destination, readonly options as std.fs.CopyOptions ) where std.fs.private.is_path_like( std.refl.typeof( source ) ) and std.fs.private.is_path_like( std.refl.typeof( destination ) )
		std.fs.private.copy_one( std.fs.Path( source ), std.fs.Path( destination ), options.overwrite )
	endfunction

	' Copies a directory and everything in it.  The links in it are copied as
	' links.  When it fails, what was copied is left
	function copy_tree( readonly source, readonly destination ) where std.fs.private.is_path_like( std.refl.typeof( source ) ) and std.fs.private.is_path_like( std.refl.typeof( destination ) )
		std.fs.private.copy_all( std.fs.Path( source ), std.fs.Path( destination ), false )
	endfunction

	function copy_tree( readonly source, readonly destination, readonly options as std.fs.CopyOptions ) where std.fs.private.is_path_like( std.refl.typeof( source ) ) and std.fs.private.is_path_like( std.refl.typeof( destination ) )
		std.fs.private.copy_all( std.fs.Path( source ), std.fs.Path( destination ), options.overwrite )
	endfunction

	' Gives a file, a link or a directory another name, which must not be taken.
	' A file or a link can go to another file system: it is copied and then
	' removed, which others can see part of, and which can fail with both there.
	' A directory cannot, and throws with the kind cross_device
	function move( readonly source, readonly destination ) where std.fs.private.is_path_like( std.refl.typeof( source ) ) and std.fs.private.is_path_like( std.refl.typeof( destination ) )
		std.fs.private.move_all( std.fs.Path( source ), std.fs.Path( destination ) )
	endfunction
endnamespace

' PROVIDES: std.fs.Path std.fs.PathName std.fs.PathComponent std.fs.PathComponentKind
' ----------------------------------------------------------------------------
' Paths
' ----------------------------------------------------------------------------
' import std.fs: paths, which are the bytes that the system names files with,
' and need not be text.  Nothing here looks at the file system.
'
' The two grammars, POSIX (0) and Windows (1), are one class, so that each can
' be tested on any system.  std.fs.Path is the POSIX one, as only Linux is
' supported so far.  The Windows backend makes it follow the target

namespace std.fs
	' What a component of a path is
	enum PathComponentKind
		' The root, such as / or C:\
		root
		' .
		current
		' ..
		parent
		name
	endenum

	alias Path = std.fs.private.BasicPath( of 0 )
	alias PathName = std.fs.private.BasicName( of 0 )
	alias PathComponent = std.fs.private.BasicComponent( of 0 )
endnamespace

namespace std.fs.private
	alias PosixPath = std.fs.private.BasicPath( of 0 )
	alias WindowsPath = std.fs.private.BasicPath( of 1 )
	alias PosixName = std.fs.private.BasicName( of 0 )
	alias WindowsName = std.fs.private.BasicName( of 1 )

	' What a member function that takes a path can be given
	function is_path_like( T as Type const ) as Boolean
		return T is String or T is std.CString or T is std.CStringView or T is std.fs.private.PosixPath or T is std.fs.private.WindowsPath or T is std.fs.private.PosixName or T is std.fs.private.WindowsName
	endfunction

	function fail( readonly source as String, readonly why as String )
		throw std.fs.FileSystemError( std.fs.FileSystemErrorKind.invalid_path, std.fs.FileSystemOperation.parse, source, 0 as UInt64, std.fs.ErrorDomain.errno, "Cannot use path " + source + ": " + why )
	endfunction

	' The text to show for bytes, which need not be UTF-8.  A byte that is not
	' part of valid UTF-8, or is a control character, is shown as \xNN
	function display_text( readonly bytes as Byte[] ) as String
		var text = ""
		var at = 0
		while at < bytes.size( )
			var lead = bytes[at] as UInt8 as Int64
			var length = 1
			if lead >= 240 then
				length = 4
			elseif lead >= 224 then
				length = 3
			elseif lead >= 192 then
				length = 2
			endif
			var shown = false
			if lead >= 32 and lead <> 127 and at + length <= bytes.size( ) then
				var one = std.try_decode_utf8( bytes.slice( at, length ) )
				if one.has_value( ) then
					text.append( one.value( ) )
					at = at + length
					shown = true
				endif
			endif
			if not shown then
				const digits = "0123456789abcdef"
				text.append( "\\x" + ( digits[lead / 16] as String ) + digits[lead % 16] )
				at = at + 1
			endif
		wend
		return text
	endfunction

	' Whether the units are the bytes of native from start up to stop
	function units_equal( readonly native as std.CString, start as Int64, stop as Int64, readonly units as Char8[] ) as Boolean
		if stop - start <> units.size( ) then
			return false
		endif
		for n = 0 to units.size( )
			if native[start + n] as UInt8 <> units[n] as UInt32 as UInt8 then
				return false
			endif
		next
		return true
	endfunction

	unsafe function text_equals( readonly native as std.CString, start as Int64, stop as Int64, readonly text as String ) as Boolean
		var count = text.__UnitCount( )
		if count = 0 then
			return start = stop
		endif
		return std.fs.private.units_equal( native, start, stop, std.sys.view( Char8, text.__FirstUnit( ), count ) )
	endfunction

	' Where part of a path is, from start up to stop
	class Span
		var start = 0
		var stop = 0
	endclass

	' One part of a path
	class BasicComponent( of Windows as Int64 const )
		var kind = std.fs.PathComponentKind.name
		var value as std.fs.private.BasicPath( of Windows )
	endclass

	' A single name: not empty, without separators or 0 bytes, and not . or ..
	class BasicName( of Windows as Int64 const )
		private var path as std.fs.private.BasicPath( of Windows )

		function BasicName( readonly name )
			path = std.fs.private.BasicPath( of Windows )( name )
			if not path.__IsName( ) then
				std.fs.private.fail( path.to_display_string( ), "it is not a single name" )
			endif
		endfunction

		function as_path( ) as std.fs.private.BasicPath( of Windows )
			return path
		endfunction

		function stem( ) as std.fs.private.BasicPath( of Windows )
			return path.stem( )
		endfunction

		function extension( ) as std.fs.private.BasicPath( of Windows )
			return path.extension( )
		endfunction

		function to_string( ) as String
			return path.to_string( )
		endfunction

		function try_to_string( ) as std.Optional( of String )
			return path.try_to_string( )
		endfunction

		function to_display_string( ) as String
			return path.to_display_string( )
		endfunction

		function hash( ) as UInt64
			return path.hash( )
		endfunction
	endclass

	' The bytes that name a file.  Two are equal when their bytes are, which says
	' nothing of whether they name the same file
	class BasicPath( of Windows as Int64 const )
		private var native as std.CString

		' The empty path
		function BasicPath( )
		endfunction

		function BasicPath( readonly text as String )
			var bytes = text as Byte[]
			foreach b in bytes
				if b as UInt8 = 0 as UInt8 then
					std.fs.private.fail( std.fs.private.display_text( bytes ), "it has a 0 byte" )
				endif
			next
			native = std.CString( bytes )
		endfunction

		' The bytes as they are, which need not be UTF-8
		function BasicPath( readonly bytes as std.CString )
			native = bytes
		endfunction

		unsafe function BasicPath( readonly bytes as std.CStringView )
			pre( not bytes.is_null( ), "path cannot be null" )
			native = std.CString( bytes )
		endfunction

		function BasicPath( readonly name as std.fs.private.BasicName( of Windows ) )
			self = name.as_path( )
		endfunction

		' ----- Bytes -----

		private function unit( at as Int64 ) as UInt8
			return native[at] as UInt8
		endfunction

		private function size_of( ) as Int64
			return native.size( )
		endfunction

		private function is_separator( at as Int64 ) as Boolean
			var u = unit( at )
			if Windows = 1 then
				' In \\?\ only \ separates
				return u = 92 as UInt8 or ( u = 47 as UInt8 and not is_verbatim( ) )
			else
				return u = 47 as UInt8
			endif
		endfunction

		private function is_verbatim( ) as Boolean
			return Windows = 1 and size_of( ) >= 4 and unit( 0 ) = 92 as UInt8 and unit( 1 ) = 92 as UInt8 and unit( 2 ) = 63 as UInt8 and unit( 3 ) = 92 as UInt8
		endfunction

		private function separator( ) as UInt8
			if Windows = 1 then
				return 92 as UInt8
			else
				return 47 as UInt8
			endif
		endfunction

		private function append_to( bytes as Byte[] mutable, start as Int64, stop as Int64 )
			for n = start to stop
				bytes.append( native[n] )
			next
		endfunction

		private function all_bytes( ) as Byte[]
			var bytes as Byte[]
			append_to( bytes, 0, size_of( ) )
			return bytes
		endfunction

		private function made_of( readonly bytes as Byte[] ) as std.fs.private.BasicPath( of Windows )
			var result as std.fs.private.BasicPath( of Windows )
			result.native = std.CString( bytes )
			return result
		endfunction

		private function part( start as Int64, stop as Int64 ) as std.fs.private.BasicPath( of Windows )
			var bytes as Byte[]
			append_to( bytes, start, stop )
			return made_of( bytes )
		endfunction

		' ----- Parsing -----

		' Where the name that starts at from ends
		private function name_end( from as Int64 ) as Int64
			var at = from
			while at < size_of( )
				if is_separator( at ) then
					break
				endif
				at = at + 1
			wend
			return at
		endfunction

		private function separators_end( from as Int64 ) as Int64
			var at = from
			while at < size_of( )
				if not is_separator( at ) then
					break
				endif
				at = at + 1
			wend
			return at
		endfunction

		' The end of \\server\share\ from where the server starts
		private function share_end( from as Int64 ) as Int64
			var at = name_end( from )
			if at < size_of( ) then
				at = name_end( at + 1 )
				if at < size_of( ) then
					at = at + 1
				endif
			endif
			return at
		endfunction

		' How many bytes the root is, such as 1 for /a and 3 for C:\a
		private function root_size( ) as Int64
			var size = size_of( )
			if size = 0 then
				return 0
			endif
			if Windows = 0 then
				return separators_end( 0 )
			endif
			if size >= 2 and is_separator( 0 ) and is_separator( 1 ) then
				' \\?\ and \\.\
				if size >= 4 and ( unit( 2 ) = 63 as UInt8 or unit( 2 ) = 46 as UInt8 ) and is_separator( 3 ) then
					if size >= 8 and unit( 4 ) = 85 as UInt8 and unit( 5 ) = 78 as UInt8 and unit( 6 ) = 67 as UInt8 and is_separator( 7 ) then
						return share_end( 8 )
					endif
					var at = name_end( 4 )
					if at < size then
						at = at + 1
					endif
					return at
				endif
				if size > 2 and not is_separator( 2 ) then
					return share_end( 2 )
				endif
			endif
			if size >= 2 and unit( 1 ) = 58 as UInt8 then
				var letter = unit( 0 )
				if ( letter >= 65 as UInt8 and letter <= 90 as UInt8 ) or ( letter >= 97 as UInt8 and letter <= 122 as UInt8 ) then
					return separators_end( 2 )
				endif
			endif
			return separators_end( 0 )
		endfunction

		' The root without the separators that end it, such as C: or \\server\share
		private function root_name_size( ) as Int64
			var size = root_size( )
			while size > 0
				if not is_separator( size - 1 ) then
					break
				endif
				size = size - 1
			wend
			return size
		endfunction

		' Whether .. cannot go above the root
		private function has_root_directory( ) as Boolean
			var size = root_size( )
			if size = 0 then
				return false
			endif
			if Windows = 0 then
				return true
			endif
			return is_separator( size - 1 ) or ( size >= 2 and is_separator( 0 ) and is_separator( 1 ) )
		endfunction

		' The names after the root
		private function names( ) as std.fs.private.Span[]
			var result as std.fs.private.Span[]
			var at = separators_end( root_size( ) )
			while at < size_of( )
				var span as std.fs.private.Span
				span.start = at
				span.stop = name_end( at )
				result.append( span )
				at = separators_end( span.stop )
			wend
			return result
		endfunction

		' The root, if any, and the names
		private function parts( ) as std.fs.private.Span[]
			var result = names( )
			var root = root_size( )
			if root > 0 then
				var span as std.fs.private.Span
				span.stop = root
				result.insert( 0, span )
			endif
			return result
		endfunction

		private function is_dot( span as std.fs.private.Span ) as Boolean
			return span.stop - span.start = 1 and unit( span.start ) = 46 as UInt8
		endfunction

		private function is_dot_dot( span as std.fs.private.Span ) as Boolean
			return span.stop - span.start = 2 and unit( span.start ) = 46 as UInt8 and unit( span.start + 1 ) = 46 as UInt8
		endfunction

		' Where the filename starts, which is the end when there is none
		private function filename_start( ) as Int64
			var root = root_size( )
			var at = size_of( )
			while at > root
				if is_separator( at - 1 ) then
					break
				endif
				at = at - 1
			wend
			return at
		endfunction

		' Where the extension of the filename starts, which is the end when there
		' is none
		private function extension_start( ) as Int64
			var start = filename_start( )
			var size = size_of( )
			var span as std.fs.private.Span
			span.start = start
			span.stop = size
			if is_dot( span ) or is_dot_dot( span ) then
				return size
			endif
			var at = size - 1
			' A . that starts the name does not start an extension
			while at > start
				if unit( at ) = 46 as UInt8 then
					return at
				endif
				at = at - 1
			wend
			return size
		endfunction

		function __IsName( ) as Boolean
			var size = size_of( )
			if size = 0 then
				return false
			endif
			for n = 0 to size
				if is_separator( n ) then
					return false
				endif
			next
			var span as std.fs.private.Span
			span.stop = size
			return not is_dot( span ) and not is_dot_dot( span )
		endfunction

		' ----- Inspection -----

		function empty( ) as Boolean
			return size_of( ) = 0
		endfunction

		function has_root( ) as Boolean
			return root_size( ) > 0
		endfunction

		function is_absolute( ) as Boolean
			var root = root_size( )
			if Windows = 0 then
				return root > 0
			endif
			if root >= 2 and is_separator( 0 ) and is_separator( 1 ) then
				return size_of( ) > 2 and not is_separator( 2 )
			endif
			return root >= 3 and unit( 1 ) = 58 as UInt8
		endfunction

		function is_relative( ) as Boolean
			return not is_absolute( )
		endfunction

		function has_filename( ) as Boolean
			return filename_start( ) < size_of( )
		endfunction

		function has_extension( ) as Boolean
			return extension_start( ) < size_of( )
		endfunction

		' Whether the extension, with its ., is the one given.  "" is no extension
		function has_extension( readonly extension as String ) as Boolean
			check_no_zero( extension )
			if not has_filename( ) then
				return false
			endif
			return std.fs.private.text_equals( native, extension_start( ), size_of( ), extension )
		endfunction

		function filename_equals( readonly name as String ) as Boolean
			check_no_zero( name )
			if not has_filename( ) then
				return false
			endif
			return std.fs.private.text_equals( native, filename_start( ), size_of( ), name )
		endfunction

		private function check_no_zero( readonly text as String )
			foreach u in text.code_units( )
				if u = 0 as Char8 then
					std.fs.private.fail( to_display_string( ), "a name cannot have a 0 byte" )
				endif
			next
		endfunction

		' Whether the parts of prefix, root and names, are the first of these
		function starts_with( readonly prefix ) as Boolean where std.fs.private.is_path_like( std.refl.typeof( prefix ) )
			var other = std.fs.private.BasicPath( of Windows )( prefix )
			var mine = parts( )
			var theirs = other.parts( )
			if theirs.size( ) > mine.size( ) then
				return false
			endif
			for n = 0 to theirs.size( )
				if not same_part( mine[n], other, theirs[n] ) then
					return false
				endif
			next
			return true
		endfunction

		' Whether the parts of suffix are the last of these.  One with a root has to
		' be all of them
		function ends_with( readonly suffix ) as Boolean where std.fs.private.is_path_like( std.refl.typeof( suffix ) )
			var other = std.fs.private.BasicPath( of Windows )( suffix )
			var mine = parts( )
			var theirs = other.parts( )
			var skip = mine.size( ) - theirs.size( )
			if skip < 0 or ( other.has_root( ) and skip <> 0 ) then
				return false
			endif
			for n = 0 to theirs.size( )
				if not same_part( mine[skip + n], other, theirs[n] ) then
					return false
				endif
			next
			return true
		endfunction

		private function same_part( span as std.fs.private.Span, readonly other as std.fs.private.BasicPath( of Windows ), theirs as std.fs.private.Span ) as Boolean
			var size = span.stop - span.start
			if size <> theirs.stop - theirs.start then
				return false
			endif
			for n = 0 to size
				if unit( span.start + n ) <> other.unit( theirs.start + n ) then
					return false
				endif
			next
			return true
		endfunction

		' The bytes, for the system's functions
		function __Native( ) as std.CString
			return native
		endfunction

		function __Same( readonly other as std.fs.private.BasicPath( of Windows ) ) as Boolean
			if size_of( ) <> other.size_of( ) then
				return false
			endif
			for n = 0 to size_of( )
				if unit( n ) <> other.unit( n ) then
					return false
				endif
			next
			return true
		endfunction

		unsafe function __IsText( readonly text as String ) as Boolean
			return std.fs.private.text_equals( native, 0, size_of( ), text )
		endfunction

		unsafe function hash( ) as UInt64
			return __HashUnits( native.__Data( ), size_of( ) )
		endfunction

		' ----- Parts -----

		function root( ) as std.fs.private.BasicPath( of Windows )
			return part( 0, root_size( ) )
		endfunction

		' Without the last name and the separators before it.  The parent of a root
		' is the root
		function parent( ) as std.fs.private.BasicPath( of Windows )
			var root = root_size( )
			var at = filename_start( )
			while at > root
				if not is_separator( at - 1 ) then
					break
				endif
				at = at - 1
			wend
			return part( 0, at )
		endfunction

		' The last name, or the empty path when it ends with a separator or is a
		' root
		function filename( ) as std.fs.private.BasicPath( of Windows )
			return part( filename_start( ), size_of( ) )
		endfunction

		function stem( ) as std.fs.private.BasicPath( of Windows )
			return part( filename_start( ), extension_start( ) )
		endfunction

		function extension( ) as std.fs.private.BasicPath( of Windows )
			return part( extension_start( ), size_of( ) )
		endfunction

		function components( ) as std.fs.private.BasicComponent( of Windows )[]
			var result as std.fs.private.BasicComponent( of Windows )[]
			var root = root_size( )
			foreach span in parts( )
				var component as std.fs.private.BasicComponent( of Windows )
				if span.start = 0 and root > 0 then
					component.kind = std.fs.PathComponentKind.root
				elseif is_dot( span ) then
					component.kind = std.fs.PathComponentKind.current
				elseif is_dot_dot( span ) then
					component.kind = std.fs.PathComponentKind.parent
				endif
				component.value = part( span.start, span.stop )
				result.append( component )
			next
			return result
		endfunction

		' ----- New paths -----

		' This, a separator when one is needed, and other, which cannot have a root
		function join( readonly other ) as std.fs.private.BasicPath( of Windows ) where std.fs.private.is_path_like( std.refl.typeof( other ) )
			var tail = std.fs.private.BasicPath( of Windows )( other )
			if tail.has_root( ) then
				std.fs.private.fail( tail.to_display_string( ), "a path with a root cannot be joined to another" )
			endif
			if empty( ) then
				return tail
			endif
			if tail.empty( ) then
				return self
			endif
			var bytes = all_bytes( )
			' C: and a name stay relative to the drive
			var drive_only = Windows = 1 and size_of( ) = 2 and root_size( ) = 2
			if not is_separator( size_of( ) - 1 ) and not drive_only then
				bytes.append( separator( ) as Byte )
			endif
			tail.append_to( bytes, 0, tail.size_of( ) )
			return made_of( bytes )
		endfunction

		function append_name( readonly name as std.fs.private.BasicName( of Windows ) ) as std.fs.private.BasicPath( of Windows )
			return join( name.as_path( ) )
		endfunction

		function with_filename( readonly name as std.fs.private.BasicName( of Windows ) ) as std.fs.private.BasicPath( of Windows )
			if not has_filename( ) then
				return append_name( name )
			endif
			var bytes as Byte[]
			append_to( bytes, 0, filename_start( ) )
			var tail = name.as_path( )
			tail.append_to( bytes, 0, tail.size_of( ) )
			return made_of( bytes )
		endfunction

		' extension is "" or starts with a .
		function with_extension( readonly extension as String ) as std.fs.private.BasicPath( of Windows )
			var start = filename_start( )
			var span as std.fs.private.Span
			span.start = start
			span.stop = size_of( )
			if start = size_of( ) or is_dot( span ) or is_dot_dot( span ) then
				std.fs.private.fail( to_display_string( ), "it has no filename to give an extension" )
			endif
			var tail = std.fs.private.BasicPath( of Windows )( extension )
			if not tail.empty( ) then
				var good = tail.unit( 0 ) = 46 as UInt8
				for n = 0 to tail.size_of( )
					if tail.is_separator( n ) then
						good = false
					endif
				next
				if not good then
					std.fs.private.fail( tail.to_display_string( ), "an extension starts with . and has no separator" )
				endif
			endif
			var bytes as Byte[]
			append_to( bytes, 0, extension_start( ) )
			tail.append_to( bytes, 0, tail.size_of( ) )
			return made_of( bytes )
		endfunction

		function without_extension( ) as std.fs.private.BasicPath( of Windows )
			return part( 0, extension_start( ) )
		endfunction

		' Without . names, and without .. and the name before it.  This can name
		' another file when a name is a symbolic link
		function normalize_lexically( ) as std.fs.private.BasicPath( of Windows )
			if empty( ) then
				return self
			endif
			var kept as std.fs.private.Span[]
			foreach span in names( )
				if is_dot( span ) then
					continue
				endif
				if is_dot_dot( span ) then
					if not kept.is_empty( ) then
						if not is_dot_dot( kept[kept.size( ) - 1] ) then
							_ = kept.pop( )
							continue
						endif
					elseif has_root_directory( ) then
						continue
					endif
				endif
				kept.append( span )
			next

			var bytes as Byte[]
			append_to( bytes, 0, root_size( ) )
			for n = 0 to kept.size( )
				if n > 0 then
					bytes.append( separator( ) as Byte )
				endif
				append_to( bytes, kept[n].start, kept[n].stop )
			next
			if not kept.is_empty( ) then
				if is_separator( size_of( ) - 1 ) and not is_dot_dot( kept[kept.size( ) - 1] ) then
					bytes.append( separator( ) as Byte )
				endif
			endif
			if bytes.is_empty( ) then
				bytes.append( 46 as UInt8 as Byte )
			endif
			return made_of( bytes )
		endfunction

		' The path that leads from base to this, worked out from the names alone
		function relative_to( readonly base ) as std.fs.private.BasicPath( of Windows ) where std.fs.private.is_path_like( std.refl.typeof( base ) )
			var from = std.fs.private.BasicPath( of Windows )( base )
			if not root( ).__Same( from.root( ) ) then
				std.fs.private.fail( to_display_string( ), "it does not have the root of " + from.to_display_string( ) )
			endif
			var mine = without_dots( )
			var theirs = from.without_dots( )
			var common = 0
			while common < mine.size( ) and common < theirs.size( )
				if not same_part( mine[common], from, theirs[common] ) then
					break
				endif
				common = common + 1
			wend
			var bytes as Byte[]
			for n = common to theirs.size( )
				if from.is_dot_dot( theirs[n] ) then
					std.fs.private.fail( to_display_string( ), "where .. in " + from.to_display_string( ) + " leads is not known" )
				endif
				add_name( bytes )
				bytes.append( 46 as UInt8 as Byte )
				bytes.append( 46 as UInt8 as Byte )
			next
			for n = common to mine.size( )
				add_name( bytes )
				append_to( bytes, mine[n].start, mine[n].stop )
			next
			if bytes.is_empty( ) then
				bytes.append( 46 as UInt8 as Byte )
			endif
			return made_of( bytes )
		endfunction

		private function add_name( bytes as Byte[] mutable )
			if not bytes.is_empty( ) then
				bytes.append( separator( ) as Byte )
			endif
		endfunction

		private function without_dots( ) as std.fs.private.Span[]
			var result as std.fs.private.Span[]
			foreach span in names( )
				if not is_dot( span ) then
					result.append( span )
				endif
			next
			return result
		endfunction

		' This when it is absolute, and otherwise where it leads from base
		function resolve_against( readonly base ) as std.fs.private.BasicPath( of Windows ) where std.fs.private.is_path_like( std.refl.typeof( base ) )
			if is_absolute( ) then
				return self
			endif
			var from = std.fs.private.BasicPath( of Windows )( base )
			var root = root_size( )
			if root = 0 then
				return from.join( self )
			endif
			' Only Windows has a root that is not absolute
			if is_separator( 0 ) then
				var bytes as Byte[]
				from.append_to( bytes, 0, from.root_name_size( ) )
				append_to( bytes, 0, size_of( ) )
				return made_of( bytes )
			endif
			if not part( 0, root ).__Same( from.part( 0, from.root_name_size( ) ) ) then
				std.fs.private.fail( to_display_string( ), "it is on another drive than " + from.to_display_string( ) )
			endif
			return from.join( part( root, size_of( ) ) )
		endfunction

		' ----- Text -----

		' The path as text.  Throws when it is not valid UTF-8
		function to_string( ) as String
			var text = try_to_string( )
			if not text.has_value( ) then
				var shown = to_display_string( )
				throw std.fs.FileSystemError( std.fs.FileSystemErrorKind.invalid_encoding, std.fs.FileSystemOperation.parse, shown, 0 as UInt64, std.fs.ErrorDomain.errno, "Cannot use path " + shown + ": it is not valid UTF-8" )
			endif
			return text.value( )
		endfunction

		function try_to_string( ) as std.Optional( of String )
			return std.try_decode_utf8( all_bytes( ) )
		endfunction

		' Text to show, which cannot be made back into the path
		function to_display_string( ) as String
			return std.fs.private.display_text( all_bytes( ) )
		endfunction
	endclass
endnamespace

operator =( of W as Int64 const )( readonly a as std.fs.private.BasicPath( of W ), readonly b as std.fs.private.BasicPath( of W ) ) precedence 10 as Boolean
	return a.__Same( b )
endoperator

operator <>( of W as Int64 const )( readonly a as std.fs.private.BasicPath( of W ), readonly b as std.fs.private.BasicPath( of W ) ) precedence 10 as Boolean
	return not a.__Same( b )
endoperator

operator =( of W as Int64 const )( readonly a as std.fs.private.BasicPath( of W ), readonly b as String ) precedence 10 as Boolean
	return a.__IsText( b )
endoperator

operator <>( of W as Int64 const )( readonly a as std.fs.private.BasicPath( of W ), readonly b as String ) precedence 10 as Boolean
	return not a.__IsText( b )
endoperator

operator =( of W as Int64 const )( readonly a as std.fs.private.BasicName( of W ), readonly b as std.fs.private.BasicName( of W ) ) precedence 10 as Boolean
	return a.as_path( ).__Same( b.as_path( ) )
endoperator

operator <>( of W as Int64 const )( readonly a as std.fs.private.BasicName( of W ), readonly b as std.fs.private.BasicName( of W ) ) precedence 10 as Boolean
	return not a.as_path( ).__Same( b.as_path( ) )
endoperator

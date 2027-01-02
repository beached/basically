' EXPECT: exit 0
' OUTPUT: done
' std.fs.Path: parsing, joining and the rest of what is worked out from the
' bytes of a path, in both grammars.  A line is printed for what is wrong
import std.fs
import std.hash_map

alias Path = std.fs.Path
alias Win = std.fs.private.BasicPath( of 1 )
alias Name = std.fs.PathName

function Check( what as String, readonly got, readonly want as String )
	var text = got.to_display_string( )
	if text <> want then
		std.io.println( "{}: got [{}], want [{}]", what, text, want )
	endif
endfunction

function Check( what as String, got as Boolean, want as Boolean )
	if got <> want then
		std.io.println( "{}: got {}", what, got )
	endif
endfunction

' root, parent, filename, stem and extension of a path
function Split( readonly p, root as String, parent as String, filename as String, stem as String, extension as String )
	var text = p.to_display_string( )
	Check( "root of " + text, p.root( ), root )
	Check( "parent of " + text, p.parent( ), parent )
	Check( "filename of " + text, p.filename( ), filename )
	Check( "stem of " + text, p.stem( ), stem )
	Check( "extension of " + text, p.extension( ), extension )
endfunction

function Components( readonly p ) as String
	var text = ""
	foreach c in p.components( )
		var kind = "n"
		switch c.kind
		case std.fs.PathComponentKind.root
			kind = "r"
		case std.fs.PathComponentKind.current
			kind = "c"
		case std.fs.PathComponentKind.parent
			kind = "p"
		case std.fs.PathComponentKind.name
			kind = "n"
		endswitch
		text.append( kind + "[" + c.value.to_display_string( ) + "]" )
	next
	return text
endfunction

function Kind( work ) as String
	try
		_ = work( )
	catch( e as std.fs.FileSystemError )
		if e.operation <> std.fs.FileSystemOperation.parse then
			return "another operation"
		endif
		if e.kind = std.fs.FileSystemErrorKind.invalid_path then
			return "path"
		endif
		if e.kind = std.fs.FileSystemErrorKind.invalid_encoding then
			return "encoding"
		endif
		return "another kind"
	endtry
	return "nothing"
endfunction

function Fails( what as String, work )
	var kind = Kind( work )
	if kind <> "path" then
		std.io.println( "{}: threw {}", what, kind )
	endif
endfunction

function Posix( )
	Split( Path( "/foo/bar" ), "/", "/foo", "bar", "bar", "" )
	Split( Path( "foo/bar" ), "", "foo", "bar", "bar", "" )
	Split( Path( "foo//bar" ), "", "foo", "bar", "bar", "" )
	Split( Path( "foo/" ), "", "foo", "", "", "" )
	Split( Path( "foo" ), "", "", "foo", "foo", "" )
	Split( Path( "/" ), "/", "/", "", "", "" )
	Split( Path( "//a" ), "//", "//", "a", "a", "" )
	Split( Path( "" ), "", "", "", "", "" )
	Split( Path( ".foo" ), "", "", ".foo", ".foo", "" )
	Split( Path( ".foo.txt" ), "", "", ".foo.txt", ".foo", ".txt" )
	Split( Path( "foo." ), "", "", "foo.", "foo", "." )
	Split( Path( "foo.tar.gz" ), "", "", "foo.tar.gz", "foo.tar", ".gz" )
	Split( Path( "../foo" ), "", "..", "foo", "foo", "" )
	Split( Path( "a/.." ), "", "a", "..", "..", "" )
	Split( Path( "a/." ), "", "a", ".", ".", "" )
	' \ and : are bytes like any other
	Split( Path( "C:\\a" ), "", "", "C:\\a", "C:\\a", "" )

	Check( "absolute", Path( "/a" ).is_absolute( ), true )
	Check( "relative", Path( "a" ).is_relative( ), true )
	Check( "empty", Path( ).empty( ), true )
	Check( "no filename", Path( "a/" ).has_filename( ), false )
	Check( "components", Components( Path( "/a/./../b/" ) ) = "r[/]n[a]c[.]p[..]n[b]", true )

	Check( "join", Path( "/home" ).join( "a" ), "/home/a" )
	Check( "join two", Path( "/home" ).join( "a/src" ), "/home/a/src" )
	Check( "join up", Path( "/home" ).join( "../a" ), "/home/../a" )
	Check( "join after /", Path( "/" ).join( "a" ), "/a" )
	Check( "join to empty", Path( "" ).join( "a" ), "a" )
	Check( "join empty", Path( "a" ).join( "" ), "a" )
	Check( "join a Path", Path( "a" ).join( Path( "b" ) ), "a/b" )
	Check( "append_name", Path( "a" ).append_name( Name( "b" ) ), "a/b" )
	Fails( "join a root", function( ) Path( "a" ).join( "/etc" ) )
	Fails( "name with /", function( ) Name( "a/b" ) )
	Fails( "name ..", function( ) Name( ".." ) )
	Fails( "name .", function( ) Name( "." ) )
	Fails( "empty name", function( ) Name( "" ) )
	Fails( "0 byte", function( ) Path( "a\0b" ) )

	Check( "with_filename", Path( "/a/b.txt" ).with_filename( Name( "c" ) ), "/a/c" )
	Check( "with_filename of a directory", Path( "a/" ).with_filename( Name( "c" ) ), "a/c" )
	Check( "with_extension", Path( "/a/b.txt" ).with_extension( ".o" ), "/a/b.o" )
	Check( "with_extension added", Path( "b" ).with_extension( ".o" ), "b.o" )
	Check( "with_extension none", Path( "b.txt" ).with_extension( "" ), "b" )
	Check( "without_extension", Path( "a.d/b.tar.gz" ).without_extension( ), "a.d/b.tar" )
	Check( "without_extension none", Path( "a/" ).without_extension( ), "a/" )
	Fails( "extension without .", function( ) Path( "b" ).with_extension( "o" ) )
	Fails( "extension with /", function( ) Path( "b" ).with_extension( ".o/x" ) )
	Fails( "extension of no name", function( ) Path( "a/" ).with_extension( ".o" ) )
	Fails( "extension of ..", function( ) Path( ".." ).with_extension( ".o" ) )

	Check( "normalize", Path( "a/./b/../c" ).normalize_lexically( ), "a/c" )
	Check( "normalize above", Path( "../a/../.." ).normalize_lexically( ), "../.." )
	Check( "normalize above root", Path( "/../a" ).normalize_lexically( ), "/a" )
	Check( "normalize trailing", Path( "a//b/" ).normalize_lexically( ), "a/b/" )
	Check( "normalize to .", Path( "a/.." ).normalize_lexically( ), "." )
	Check( "normalize empty", Path( "" ).normalize_lexically( ), "" )

	Check( "relative_to", Path( "/a/b/c" ).relative_to( "/a" ), "b/c" )
	Check( "relative_to up", Path( "/a/x" ).relative_to( "/a/b/c" ), "../../x" )
	Check( "relative_to itself", Path( "a/b" ).relative_to( "a/./b/" ), "." )
	Fails( "relative_to another root", function( ) Path( "/a" ).relative_to( "a" ) )
	Fails( "relative_to past ..", function( ) Path( "a" ).relative_to( ".." ) )
	Check( "resolve relative", Path( "b" ).resolve_against( "/a" ), "/a/b" )
	Check( "resolve absolute", Path( "/b" ).resolve_against( "/a" ), "/b" )

	var p = Path( "/foo/bar.bas" )
	Check( "has_extension", p.has_extension( ), true )
	Check( "has_extension .bas", p.has_extension( ".bas" ), true )
	Check( "has_extension bas", p.has_extension( "bas" ), false )
	Check( "has_extension none", Path( "a" ).has_extension( "" ), true )
	Check( "has_extension no name", Path( "a/" ).has_extension( "" ), false )
	Check( "filename_equals", p.filename_equals( "bar.bas" ), true )
	Check( "filename_equals other", p.filename_equals( "bar" ), false )
	Check( "starts_with", p.starts_with( "/foo" ), true )
	Check( "starts_with part of a name", Path( "/foo/barn" ).starts_with( "/foo/bar" ), false )
	Check( "starts_with no root", p.starts_with( "foo" ), false )
	Check( "starts_with empty", p.starts_with( "" ), true )
	Check( "ends_with", p.ends_with( "bar.bas" ), true )
	Check( "ends_with part of a name", p.ends_with( "ar.bas" ), false )
	Check( "ends_with all", p.ends_with( "/foo/bar.bas" ), true )
	Check( "ends_with a root", p.ends_with( "/bar.bas" ), false )

	Check( "= text", p = "/foo/bar.bas", true )
	Check( "<> text", p <> "/foo", true )
	Check( "= path", p = Path( "/foo/bar.bas" ), true )
	Check( "= is of bytes", Path( "a/b" ) = Path( "a//b" ), false )
	Check( "extension = text", p.extension( ) = ".bas", true )
	Check( "names", Name( "a" ) = Name( "a" ), true )

	var seen as std.HashMap( of Path, Int64 )
	seen[p] = 1
	seen[Path( "x" )] = 2
	Check( "map key", seen[Path( "/foo/bar.bas" )] = 1 and seen.size( ) = 2, true )
endfunction

function Windows( )
	Split( Win( "C:\\foo\\bar.txt" ), "C:\\", "C:\\foo", "bar.txt", "bar", ".txt" )
	Split( Win( "C:foo" ), "C:", "C:", "foo", "foo", "" )
	Split( Win( "\\foo" ), "\\", "\\", "foo", "foo", "" )
	Split( Win( "a/b\\c" ), "", "a/b", "c", "c", "" )
	Split( Win( "\\\\server\\share\\foo" ), "\\\\server\\share\\", "\\\\server\\share\\", "foo", "foo", "" )
	Split( Win( "\\\\?\\C:\\foo" ), "\\\\?\\C:\\", "\\\\?\\C:\\", "foo", "foo", "" )
	Split( Win( "\\\\?\\UNC\\s\\h\\foo" ), "\\\\?\\UNC\\s\\h\\", "\\\\?\\UNC\\s\\h\\", "foo", "foo", "" )
	' In \\?\ a / is part of a name
	Split( Win( "\\\\?\\C:\\a/b" ), "\\\\?\\C:\\", "\\\\?\\C:\\", "a/b", "a/b", "" )

	Check( "drive absolute", Win( "C:\\a" ).is_absolute( ), true )
	Check( "drive relative", Win( "C:a" ).is_absolute( ), false )
	Check( "current drive", Win( "\\a" ).is_absolute( ), false )
	Check( "current drive has a root", Win( "\\a" ).has_root( ), true )
	Check( "share", Win( "\\\\s\\h" ).is_absolute( ), true )
	Check( "win join", Win( "C:\\a" ).join( "b/c" ), "C:\\a\\b/c" )
	Check( "win join drive", Win( "C:" ).join( "b" ), "C:b" )
	Fails( "win join drive relative", function( ) Win( "a" ).join( "C:b" ) )
	Fails( "win join rooted", function( ) Win( "a" ).join( "\\b" ) )
	Check( "win normalize", Win( "C:\\a\\..\\..\\b/c" ).normalize_lexically( ), "C:\\b\\c" )
	Check( "win normalize drive relative", Win( "C:..\\a" ).normalize_lexically( ), "C:..\\a" )
	Check( "win relative_to", Win( "C:\\a\\b" ).relative_to( "C:\\c" ), "..\\a\\b" )
	Fails( "win relative_to another drive", function( ) Win( "C:\\a" ).relative_to( "D:\\a" ) )
	Check( "win resolve current drive", Win( "\\x" ).resolve_against( "C:\\a\\b" ), "C:\\x" )
	Check( "win resolve drive relative", Win( "C:x" ).resolve_against( "C:\\a" ), "C:\\a\\x" )
	Fails( "win resolve another drive", function( ) Win( "D:x" ).resolve_against( "C:\\a" ) )
endfunction

' Bytes that are not UTF-8 stay as they are
function Bytes( )
	var native = std.CString( { 97u8 as Byte, 47u8 as Byte, 255u8 as Byte, 46u8 as Byte, 254u8 as Byte } )
	var p = Path( native )
	Check( "shown", p, "a/\\xff.\\xfe" )
	Check( "filename shown", p.filename( ), "\\xff.\\xfe" )
	Check( "no text", p.try_to_string( ).has_value( ), false )
	var kind = Kind( function( ) p.to_string( ) )
	Check( "to_string throws", kind = "encoding", true )
	Check( "joined keeps the bytes", p.parent( ).join( p.filename( ) ) = p, true )
	Check( "control characters shown", Path( "a\nb" ), "a\\x0ab" )
	Check( "text kept", Path( "caf\u00E9/\u65E5" ).to_string( ) = "caf\u00E9/\u65E5", true )
	Check( "shown as it is", Path( "caf\u00E9" ), "caf\u00E9" )
endfunction

function Main( args as std.CString[] ) as Int32
	Posix( )
	Windows( )
	Bytes( )
	Check( "an argument", Path( args[0] ).has_filename( ), true )
	std.io.println( "done" )
	return 0
endfunction

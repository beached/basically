' EXPECT: exit 0
' OUTPUT: plain 3600 AAA
' OUTPUT: rule 10800 XYZ
' OUTPUT: no footer 3600 AAA
' OUTPUT: There is no time zone short
' OUTPUT: There is no time zone words
' OUTPUT: There is no time zone bad_rule
' Zone files that this program writes, in a directory that TZDIR names
import std.time
import std.time_zone

declare function mkdtemp lib "c" ( pattern as Char8[] mutable ) as Handle
declare function setenv lib "c" ( name as std.CStringView, value as std.CStringView, overwrite as Int32 ) as Int32
declare function remove lib "c" ( path as std.CStringView ) as Int32

function Byte4( bytes as Byte[] mutable, value as Int64 )
	foreach shift in { 16777216, 65536, 256, 1 }
		bytes.append( ( ( value / shift % 256 ) as UInt8 ) as Byte )
	next
endfunction

function Text( bytes as Byte[] mutable, readonly text as String )
	foreach unit in text.code_units( )
		bytes.append( ( unit as UInt8 ) as Byte )
	next
endfunction

' A header, and one type an hour ahead of UTC with no changes
function Part( bytes as Byte[] mutable )
	Text( bytes, "TZif2" )
	for n = 0 to 15
		bytes.append( ( 0 as UInt8 ) as Byte )
	next
	foreach count in { 0, 0, 0, 0, 1, 4 }
		Byte4( bytes, count )
	next
	Byte4( bytes, 3600 )
	bytes.append( ( 0 as UInt8 ) as Byte )
	bytes.append( ( 0 as UInt8 ) as Byte )
	Text( bytes, "AAA" )
	bytes.append( ( 0 as UInt8 ) as Byte )
endfunction

unsafe function Save( readonly path as String, readonly bytes as Byte[] )
	var file = std.io.File( path, "wb" )
	file.write_bytes( bytes )
endfunction

unsafe function Show( readonly name as String, readonly label as String )
	try
		var info = std.time_zone.locate_zone( name ).info( std.time.SysSeconds( std.time.Seconds( 0 ) ) )
		std.io.dumpln( " ", label, info.offset.count( ), info.abbreviation )
	catch( e as std.ErrorType )
		std.io.println( e.message( ) )
	endtry
endfunction

unsafe function Main( ) as Int32
	var pattern = "/tmp/basically_zones_XXXXXX".code_units( )
	pattern.append( 0 as Char8 )
	std.ensure( not std.is_null( mkdtemp( pattern ) ), "a temporary directory" )
	var directory = String( pattern.slice( 0, pattern.size( ) - 1 ) )
	_ = setenv( "TZDIR", directory, 1 as Int32 )

	var part as Byte[]
	Part( part )
	var plain = part
	foreach byte in part
		plain.append( byte )
	next
	var with_rule = plain
	Text( with_rule, "\n<XYZ>-3\n" )
	var bad_rule = plain
	Text( bad_rule, "\nnot a rule\n" )
	var no_footer = plain
	Text( no_footer, "XYZ-3" )
	var empty_footer = plain
	Text( empty_footer, "\n\n" )
	var words as Byte[]
	Text( words, "this is not a zone file at all, but it is long enough" )

	Save( directory + "/plain", empty_footer )
	Save( directory + "/rule", with_rule )
	Save( directory + "/no_footer", no_footer )
	Save( directory + "/short", plain.slice( 0, 50 ) )
	Save( directory + "/words", words )
	Save( directory + "/bad_rule", bad_rule )

	Show( "plain", "plain" )
	Show( "rule", "rule" )
	Show( "no_footer", "no footer" )
	Show( "short", "short" )
	Show( "words", "words" )
	Show( "bad_rule", "bad rule" )

	foreach name in { "plain", "rule", "no_footer", "short", "words", "bad_rule" }
		_ = remove( directory + "/" + name )
	next
	_ = remove( directory )
	return 0
endfunction

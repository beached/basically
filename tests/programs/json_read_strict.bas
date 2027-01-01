' EXPECT: exit 0
' OUTPUT: 1 2
' OUTPUT: 7 unknown_member: Point has no member "z", at byte 7
' OUTPUT: 7 unknown_member: Point has no member "skipped", at byte 7
' OUTPUT: 11 unknown_member: Size has no member "depth", at byte 11
' OUTPUT: 1
' OUTPUT: 7 8
' A strict class or block refuses a key that it has no member for.  Classes are
' also read from a mapped file
import std.json

alias io = std.io

declare function getpid lib "c" ( ) as Int32
declare function delete_file lib "c" alias "unlink" ( path as std.CString ) as Int32

@std.json.strict
class Point
	var x = 0
	var y = 0
	@std.json.ignored @std.json.default_value( 0 ) var skipped = 0
endclass

class Size
	var width = 0
endclass

@std.json.strict
customize std.json.Mapping( of Size )
	member width
endcustomize

class Loose
	var x = 0
endclass

function check( T as Type const, readonly text )
	try
		_ = std.json.from_json( T, text )
		std.io.println( "read" )
	catch( e as std.json.ParseError )
		std.io.println( "{} {}: {}", e.offset, e.reason, e as String )
	endtry
endfunction

unsafe function TestPath( ) as String
	return "basically_json_mapped_" + getpid( ) as String + ".json"
endfunction

unsafe function Main( ) as Int32
	var point = std.json.from_json( Point, "{\"y\":2,\"x\":1}" )
	std.io.println( "{} {}", point.x, point.y )

	check( Point, "{\"x\":1,\"z\":3,\"y\":2}" )
	check( Point, "{\"x\":1,\"skipped\":3,\"y\":2}" )
	check( Size, "{\"width\":1,\"depth\":2}" )
	std.io.println( std.json.from_json( Loose, "{\"x\":1,\"z\":3}" ).x )

	var path = TestPath( )
	var out = io.File( path, "w" )
	out.write( "{ \"x\": 7, \"y\": 8 }" )
	out.close( )
	var file = io.MappedFile( path )
	var mapped = std.json.from_json( Point, file )
	std.io.println( "{} {}", mapped.x, mapped.y )
	_ = delete_file( path )
	return 0
endfunction

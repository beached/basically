' EXPECT: exit 0
' OUTPUT: 5 hello hello
' OUTPUT: 10 111 104 5
' OUTPUT: 5 mine! 3
' OUTPUT: out
' OUTPUT: file abc
' OUTPUT: mapped 3
' OUTPUT: true false 5 false true
' OUTPUT: true false true true false
import std.sink
import std.source
import std.nullable

' A type with write( ) of its own needs no block
class Counter
	var count = 0

	function write( readonly bytes as View( of Byte[] ) )
		count = count + bytes.size( )
	endfunction
endclass

' A type with read( ) of its own needs none either
class Mine
	var bytes = "mine!" as Byte[]

	function read( of F )( work as F )
		return work( bytes.view( ) )
	endfunction
endclass

function send( out mutable, readonly from )
	var source as std.Source( of std.refl.typeof( from ) )
	var sink as std.Sink( of std.refl.typeof( out ) )
	source.read( from, function( bytes ) sink.write( out, bytes ) )
endfunction

function size_of( readonly from ) as Int64
	var source as std.Source( of std.refl.typeof( from ) )
	return source.read( from, function( bytes ) bytes.size( ) )
endfunction

function last_of( readonly from ) as Int64
	var source as std.Source( of std.refl.typeof( from ) )
	return source.read( from, function( bytes ) bytes[bytes.size( ) - 1] as UInt8 as Int64 )
endfunction

function describe( readonly value ) as Boolean
	return std.refl.is_customized( std.Nullable( of std.refl.typeof( value ) ) )
endfunction

function Main( ) as Int32
	var text = "hello"
	var bytes = Byte[0]
	send( bytes, text )
	var copy = ""
	send( copy, bytes )
	std.io.dumpln( " ", bytes.size( ), bytes as String, copy )

	send( bytes, text )
	std.io.dumpln( " ", bytes.size( ), last_of( text ), last_of( "h" ), size_of( "hello" as Byte[] ) )

	var counter as Counter
	send( counter, text )
	var mine as Mine
	var got = ""
	send( got, mine )
	std.io.dumpln( " ", counter.count, got, size_of( "" ) + 3 )

	var out = std.io.out
	send( out, "out\n" )

	const path = "std_customization_points.tmp"
	scope
		var file = std.io.open_write( path )
		send( file, "abc" )
	endscope
	std.io.println( "file {}", std.io.read_text( path ) )
	var mapped = std.io.MappedFile( path )
	std.io.println( "mapped {}", size_of( mapped ) )

	var n as std.Nullable( of Optional( of Int64 ) )
	var full = n.construct_value( 5 )
	var empty = n.construct_empty( )
	std.io.dumpln( " ", n.has_value( full ), n.has_value( empty ), n.get_value( full ), describe( 7 ), describe( empty ) )

	var twice = function( x as Int64 ) x * 2
	alias F = std.refl.typeof( twice )
	std.io.dumpln( " ", std.is_callable( F, Int64 ), std.is_callable( F, String ),
	               std.is_callable_as( Int64, F, Int32 ), std.is_callable_as( Int128, F, Int64 ),
	               std.is_callable_as( String, F, Int64 ) )
	return 0
endfunction

' EXPECT: exit 0
' OUTPUT: the bytes end too soon
' OUTPUT: there are bytes after the value
' OUTPUT: a Boolean is neither true nor false
' OUTPUT: a number is not a value of Color
' OUTPUT: a number is not a CodePoint
' OUTPUT: a String is not UTF-8
' OUTPUT: a length is negative or over the limit
' OUTPUT: a length is negative or over the limit
' OUTPUT: there are more items than the limit
' OUTPUT: values are inside each other deeper than the limit
' OUTPUT: there are more bytes than the limit
' OUTPUT: the invariant of Bounded does not hold: low <= high
' OUTPUT: a map has a key twice
import std.binary
import std.hash_map

enum Color
	red
endenum

class Range
	var low = 0
	var high = 10
endclass

class Bounded
	private var low = 0
	private var high = 10

	invariant( low <= high )
endclass

customize std.Binary( of Bounded )
	const allow_private = true
endcustomize

class Node
	var children as Node[]
endclass

function Try( T as Type const, readonly bytes as Byte[], readonly limits as std.binary.Limits )
	try
		_ = std.binary.decode( T, bytes, limits )
		std.io.println( "decoded" )
	catch( error as std.binary.DecodeError )
		std.io.println( "{}", error.text )
	endtry
endfunction

function Main( ) as Int32
	var limits as std.binary.Limits
	var number = std.binary.encode( 5 )
	Try( Int64, std.binary.encode( 5 as Int8 ), limits )
	Try( Int8, number, limits )
	var two = std.binary.encode( 2 as UInt8 )
	Try( Boolean, two, limits )
	Try( Color, number, limits )
	var surrogate = std.binary.encode( 55296 as UInt32 )
	Try( CodePoint, surrogate, limits )
	var text = std.binary.encode( 1 )
	text.append( 255u8 as Byte )
	Try( String, text, limits )
	var huge = std.binary.encode( 1000000000000 )
	Try( Int64[], huge, limits )
	var negative = std.binary.encode( -1 )
	Try( String, negative, limits )

	var small as std.binary.Limits
	small.max_items = 3
	var nested as Int64[][]
	nested.append( { 1, 2 } )
	nested.append( { 3 } )
	Try( Int64[][], std.binary.encode( nested ), small )

	var shallow as std.binary.Limits
	shallow.max_depth = 3
	var root as Node
	var child as Node
	child.children.append( Node( ) )
	root.children.append( child )
	Try( Node, std.binary.encode( root ), shallow )

	var tiny as std.binary.Limits
	tiny.max_bytes = 4
	Try( Int64, number, tiny )

	' The bytes of a Range whose low is above its high
	var range as Range
	range.low = 20
	Try( Bounded, std.binary.encode( range ), limits )

	var twice = std.binary.encode( 2 )
	foreach i in { 0, 1 }
		_ = i
		var key = std.binary.encode( 1 )
		twice.append_all( key )
		twice.append_all( key )
	next
	Try( std.HashMap( of Int64, Int64 ), twice, limits )
	return 0
endfunction

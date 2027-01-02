' EXPECT: exit 0
' OUTPUT: done
import std.binary
import std.hash_map

enum Color
	red
	green
endenum

variant Shape
	square as Int64
	label as String
	nothing
endvariant

class Point
	var x = 0
	var y = 0.5
endclass

class Document
	var name as String
	var points as Point[]
	var color = Color.red
	var shapes as Shape[]
	var big as UInt128
	var small as Int8
	var flags as Boolean[]
	var raw as Byte[]
	var fixed as Float32[const 3]
	var maybe as Optional( of String )
	var missing as Optional( of Int64 )
	var next_one as std.Box( of Document )
	var letter = CodePoint( "a" )
	var counts as std.HashMap( of String, Int64 )
	var seen as std.HashSet( of Int64 )
	var grid as Int64[][]
endclass

function Check( ok as Boolean, readonly what as String )
	if not ok then
		std.io.println( "wrong: {}", what )
	endif
endfunction

function Main( ) as Int32
	var document as Document
	document.name = "héllo"
	var point as Point
	point.x = -4
	document.points.append( point )
	document.color = Color.green
	document.shapes.append( Shape.square( 3 ) )
	document.shapes.append( Shape.label( "x" ) )
	document.shapes.append( Shape.nothing )
	document.big = 12345678901234567890u128
	document.small = -3i8
	document.flags.append( true )
	document.raw.append( 200u8 as Byte )
	document.fixed[2] = 1.5 as Float32
	document.maybe = Optional( of String )( "yes" )
	var inner as Document
	inner.name = "inner"
	document.next_one = std.Box( of Document )( inner )
	document.letter = CodePoint( "é" )
	_ = document.counts.insert( "one", 1 )
	_ = document.counts.insert( "two", 2 )
	_ = document.seen.insert( 7 )
	document.grid.append( { 1, 2 } )

	var bytes = std.binary.encode( document )
	var copy = std.binary.decode( Document, bytes )
	Check( copy.name = "héllo", "name" )
	Check( copy.points.size( ) = 1 and copy.points[0].x = -4 and copy.points[0].y = 0.5, "points" )
	Check( copy.color = Color.green, "color" )
	Check( std.format( "{}", copy.shapes ) = std.format( "{}", document.shapes ), "shapes" )
	Check( copy.big = 12345678901234567890u128 and copy.small = -3i8, "numbers" )
	Check( copy.flags.size( ) = 1 and copy.flags[0], "flags" )
	Check( copy.raw.size( ) = 1 and copy.raw[0] as UInt8 = 200u8, "raw" )
	Check( copy.fixed[2] = 1.5 as Float32, "fixed" )
	Check( copy.maybe.value_or( "" ) = "yes" and not copy.missing.has_value( ), "optional" )
	Check( copy.next_one.value( ).name = "inner", "box" )
	Check( copy.letter = CodePoint( "é" ), "letter" )
	Check( copy.counts.size( ) = 2 and copy.counts["two"] = 2, "map" )
	Check( copy.seen.contains( 7 ), "set" )
	Check( copy.grid.size( ) = 1 and copy.grid[0][1] = 2, "grid" )
	std.io.println( "done" )
	return 0
endfunction

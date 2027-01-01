' Reads canada.json into classes and writes it back, timing both.  The file is
' one of the usual JSON benchmark files, and is not part of this repository
'
'   basically -O3 examples/json/canada.bas -o canada
'   ./canada canada.json
' The classes have the members that JSON Link's tests read; others are skipped
import std.json
import benchmark

alias Point = Float64[const 2]

class Property
	var name = ""
endclass

class Polygon
	var type = ""
	var coordinates as Point[][]
endclass

class Feature
	var type = ""
	var properties as Property
	var geometry as Polygon
endclass

class FeatureCollection
	var type = ""
	var features as Feature[]
endclass

function Main( args as String[] ) as Int32
	if args.size( ) <> 2 then
		std.io.println( "usage: {} canada.json", args[0] )
		return 1
	endif
	var file = std.io.MappedFile( args[1] )

	var bytes = file.size( )

	var result as FeatureCollection
	benchmark.run( "canada from_json", bytes, function( )
		result = std.json.from_json( FeatureCollection, file )
	endfunction )

	var text = ""
	benchmark.run( "canada to_json", bytes, function( )
		text = std.json.to_json( result )
	endfunction )

	var again = std.json.from_json( FeatureCollection, text )
	std.io.println( "round trip: {}", std.json.to_json( again ) = text )
	return 0
endfunction

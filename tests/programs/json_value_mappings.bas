' EXPECT: exit 0
' OUTPUT: [0,1]
' OUTPUT: {"colors":["dark green"],"counts":{"a":1}}
' OUTPUT: dark 1 1
' OUTPUT: {"x":[1]}
' A type that writes and reads its own JSON, by a value mapping that a block
' picks, which is how std.json does std.HashMap
import std.hash_map
import std.json

enum Color
	red
	@std.json.name( "dark green" ) dark
endenum

class Bag( of T )
	private var items as T[]

	function add( readonly item as T )
		items.append( item )
	endfunction

	function size( ) as Int64
		return items.size( )
	endfunction

	function at( index as Int64 ) as T
		return items[index]
	endfunction
endclass

' A Bag as an array
class Items
	function write( of O, C )( out as O mutable, readonly bag, values as C )
		out.open( "[" )
		for n = 0 to bag.size( )
			out.separate( n = 0 )
			values.write( out, bag.at( n ) )
		next
		out.close( "]" )
	endfunction

	function parse( of R, C )( T as Type const, reader as R mutable, values as C ) as T
		var bag as T
		reader.begin_array( )
		while reader.has_element( )
			alias Item = std.json.Mapping( of T ).Values
			bag.add( values.parse( Item, reader ) )
		wend
		return bag
	endfunction
endclass

const items = Items( )

@items
customize( of T ) std.json.Mapping( of Bag( of T ) )
	alias Values = T
endcustomize

class Palette
	@std.json.enum_string var colors as Bag( of Color )
	var counts as std.HashMap( of String, Int64 )
endclass

function Main( ) as Int32
	var bag as Bag( of Color )
	bag.add( Color.red )
	bag.add( Color.dark )

	var chosen as Palette
	chosen.colors.add( Color.dark )
	chosen.counts["a"] = 1

	var plain = std.json.to_string( bag )
	std.io.println( plain )
	var text = std.json.to_string( chosen )
	std.io.println( text )

	var back = std.json.parse( Palette, text )
	std.io.println( "{} {} {}", back.colors.at( 0 ), back.colors.size( ), back.counts["a"] )

	var lists as std.HashMap( of String, Bag( of Int64 ) )
	var one as Bag( of Int64 )
	one.add( 1 )
	lists["x"] = one
	std.io.println( std.json.to_string( lists ) )
	return 0
endfunction

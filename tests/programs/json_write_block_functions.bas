' EXPECT: exit 0
' OUTPUT: line width
' OUTPUT: line height
' OUTPUT: function area
' OUTPUT: function last
' OUTPUT: both width
' OUTPUT: both area
' OUTPUT: both height
' OUTPUT: both last
' OUTPUT: [{"side":2,"area":4,"n":"box 2"}]
' OUTPUT: {"id":7,"kind":"safe"}
' OUTPUT: {}
' OUTPUT: {"width":3,"area":12,"height":4,"last":true}
' The member lines and functions of a std.json.Mapping block are written in the
' order they are written in the block.  With no member lines, the public members
' come first, then what the functions give.  A private function is a helper
import std.json

class Box
	var side = 2
endclass

customize std.json.Mapping( of Box )
	member side

	function area( b as Box ) as Int64
		return helper( b.side )
	endfunction

	@std.json.name( "n" )
	function label( readonly b as Box ) as String
	    return $"box {b.side}"
	endfunction

	function missing( _ as Box ) as Optional( of Int64 )
		return Optional( of Int64 )( )
	endfunction

	private function helper( side as Int64 ) as Int64
		return side * side
	endfunction
endcustomize

class Safe
	var id = 7
	private var key = "k"
endclass

' No member lines: the public members, and what the function returns
customize std.json.Mapping( of Safe )
	function kind( _ as Safe ) as String
		return "safe"
	endfunction
endcustomize

class Locked
	private var key = "k"
endclass

customize std.json.Mapping( of Locked )
endcustomize

class Rect
	var width = 3
	var height = 4
endclass

customize std.json.Mapping( of Rect )
	member width

	function area( r as Rect ) as Int64
		return r.width * r.height
	endfunction

	member height

	function last( _ as Rect ) as Boolean
		return true
	endfunction
endcustomize

const only_lines = std.refl.Items.lines

function list_items( )
	foreach item in std.refl.block_items( std.json.Mapping( of Rect ), only_lines )
		std.io.println( "line {}", item.name )
	next
	foreach item in std.refl.block_items( std.json.Mapping( of Rect ), std.refl.Items.functions )
		std.io.println( "function {}", item.name )
	next
	foreach item in std.refl.block_items( std.json.Mapping( of Rect ), std.refl.Items.functions, std.refl.Items.lines )
		std.io.println( "both {}", item.name )
	next
endfunction

function Main( ) as Int32
	list_items( )
	std.io.println( std.json.to_string( { Box( ) } ) )
	std.io.println( std.json.to_string( Safe( ) ) )
	std.io.println( std.json.to_string( Locked( ) ) )
	std.io.println( std.json.to_string( Rect( ) ) )
	return 0
endfunction

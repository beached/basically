' EXPECT: exit 0
' OUTPUT: Float64 Float64
' OUTPUT: std.String std.String
' OUTPUT: Float64
' OUTPUT: default: point point point top
' OUTPUT: block: block block, block's own
' OUTPUT: helpers: top top top, top
' OUTPUT: in lambdas: top top top, block point helper
' An ALIAS in a function hides what has its name in the namespaces around it.
' A name means what it did to whoever wrote it: in a point's default it is
' looked for from the point's namespace, and in a block from the block's.  A
' helper that only the block has does not change what a default means, also in a
' lambda that is in it
function from_top( ) as String
	return "top"
endfunction

const top_const = "top"

function top_generic( of U )( _ as U ) as String
	return "top"
endfunction

namespace outer
	alias One = std.Ratio( of 1, 1 )

	namespace inner
		class Number
		endclass

		function show( value )
			alias Number = std.refl.typeof( value )
			var n as Number
			std.io.println( "{} {}", std.refl.typename( Number ), std.refl.typename( std.refl.typeof( n ) ) )
		endfunction

		class Holder
			function show( value )
				alias One = std.refl.typeof( value )
				std.io.println( std.refl.typename( One ) )
			endfunction
		endclass
	endnamespace
endnamespace

namespace point_side
	function who( ) as String
		return "point"
	endfunction

	class Item
		var v = "point"
	endclass

	const tag = "point"

	customizable class Ask( of T )
		function direct( ) as String
			var item as Item
			return std.format( "{} {} {} {}", who( ), item.v, tag, from_top( ) )
		endfunction

		function mine( ) as String
			return "point's own"
		endfunction

		function calls_mine( ) as String
			return mine( )
		endfunction

		function other( ) as String

		function helpers( ) as String
			return std.format( "{} {} {}", from_top( ), top_const, top_generic( 1 ) )
		endfunction

		function in_lambda( ) as String
			var f = function( )
				return top_const
			endfunction
			return f( )
		endfunction

		function calls_in_lambda( ) as String
			var f = function( )
				var inner = function( )
					return std.format( "{} {} {}", from_top( ), top_const, top_generic( 1 ) )
				endfunction
				return inner( )
			endfunction
			return f( )
		endfunction

		function block_lambda( ) as String
	endclass
endnamespace

namespace block_side
	function who( ) as String
		return "block"
	endfunction

	function from_top( ) as String
		return "block"
	endfunction

	class Item
		var v = "block"
	endclass

	const tag = "block"

	class Thing
	endclass

	customize point_side.Ask( of Thing )
		private const top_const = "helper"

		private function from_top( ) as String
			return "helper"
		endfunction

		private function top_generic( of U )( _ as U ) as String
			return "helper"
		endfunction

		function mine( ) as String
			return "block's own"
		endfunction

		function other( ) as String
			return std.format( "{} {}", who( ), tag )
		endfunction

		function block_lambda( ) as String
			var f = function( )
				return std.format( "{} {} {}", who( ), point_side.tag, top_const )
			endfunction
			return f( )
		endfunction
	endcustomize
endnamespace

function Main( ) as Int32
	outer.inner.show( 2.5 )
	outer.inner.show( "s" )
	var holder as outer.inner.Holder
	holder.show( 2.5 )
	var ask as point_side.Ask( of block_side.Thing )
	std.io.println( "default: {}", ask.direct( ) )
	std.io.println( "block: {}, {}", ask.other( ), ask.calls_mine( ) )
	std.io.println( "helpers: {}, {}", ask.helpers( ), ask.in_lambda( ) )
	std.io.println( "in lambdas: {}, {}", ask.calls_in_lambda( ), ask.block_lambda( ) )
	return 0
endfunction

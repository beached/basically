' EXPECT: exit 0
' OUTPUT: origin origin! 2
' OUTPUT: origin hidden 2
' OUTPUT: 4 4
' OUTPUT: folded
' OUTPUT: origin!?
' CONSTs in classes: Class.name outside, the bare name in the class's
' functions, CONSTs and member variables, PRIVATE ones, and a class in a
' namespace
namespace geo
	class Point
		const origin_name = "origin"
		const scale = 2
		private const secret = "hidden"
		const title = origin_name + "!"
		var x = 1 * scale
		var label = origin_name

		function Describe( ) as String
			return label + " " + secret + " " + x as String
		endfunction
	endclass
endnamespace

class Grid
	const width = 4
	var cells = Int64[width]
endclass

function Main( args as String[] ) as Int32
	var p as geo.Point
	std.io.PrintLn( geo.Point.origin_name + " " + geo.Point.title + " " + geo.Point.scale as String )
	std.io.PrintLn( p.Describe( ) )
	var g as Grid
	std.io.PrintLn( g.cells.Size( ) as String + " " + Grid.width as String )
	if geo.Point.origin_name = "origin" then
		std.io.PrintLn( "folded" )
	endif
	const local = geo.Point.title + "?"
	std.io.PrintLn( local )
	return 0
endfunction

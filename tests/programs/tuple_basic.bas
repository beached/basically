' EXPECT: exit 0
' OUTPUT: 1 a 2.5 3
' OUTPUT: 7 ab 8
' OUTPUT: (7, ab, 2.5)
' OUTPUT: 3 x 0
' OUTPUT: 3 xy
' A std.Tuple holds a value of each of its types, by position
import std.tuple

function Main( ) as Int32
	var t = std.Tuple( of Int64, String, Float64 )( 1, "a", 2.5 )
	std.io.println( "{} {} {} {}", t[0], t[1], t[2], t.size( ) )
	t[0] = 7
	t.set( 1, t.get( 1 ) + "b" )
	var u = t
	u[0] = 8
	std.io.println( "{} {} {}", t.get( 0 ), t[1], u[0] )
	std.io.println( "{}", t )
	var empty = std.Tuple( of Int64[], String )( { 1, 2 }, "x" )
	std.io.println( "{} {} {}", empty[0].size( ) + 1, empty[1], 0 )
	var c = std.Tuple( of Int64, String )( 1, "x" )
	c[0] += 2
	c[1] += "y"
	std.io.println( "{} {}", c[0], c[1] )
	return 0
endfunction

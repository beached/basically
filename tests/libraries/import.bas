' EXPECT: exit 0
' OUTPUT: 3.0 12.0 48.0
' OUTPUT: 42 187 42
' OUTPUT: x 1000
' OUTPUT: 75.0
' OUTPUT: shapes.Box( of shapes.Circle )
' OUTPUT: 3
import shapes

alias Circle = shapes.Circle

' The library's own square is not this one
function square( x as Int64 ) as Int64
	return 1000
endfunction

class Triangle
	const corners = 3
endclass

function Main( args as String[] ) as Int32
	var c = Circle( 2.0 )
	std.io.println( "{} {} {}", shapes.area( shapes.unit ), c.area( ), c.twice( ).area( ) )
	std.io.println( "{} {} {}", shapes.answer( ), shapes.scopes( ), shapes.nested( ) )
	std.io.println( "{} {}", shapes.boxed( "x" ).value, shapes.apply( square, 3 ) )
	std.io.println( ( c + Circle( 3.0 ) ).area( ) )
	std.io.println( std.refl.typename( shapes.boxed( c ) ) )
	std.io.println( "{}", shapes.corners( Triangle ) )
	return 0
endfunction

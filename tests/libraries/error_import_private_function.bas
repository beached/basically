' EXPECT: error shapes.hidden is private to namespace shapes
import shapes

function Main( args as String[] ) as Int32
	std.io.println( shapes.hidden( ) )
	return 0
endfunction

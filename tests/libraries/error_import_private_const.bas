' EXPECT: error shapes.secret is PRIVATE to namespace shapes
import shapes

function Main( args as String[] ) as Int32
	std.io.println( shapes.secret )
	return 0
endfunction

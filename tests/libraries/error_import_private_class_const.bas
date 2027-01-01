' EXPECT: error shapes.Hidden is private to namespace shapes
import shapes

function Main( args as String[] ) as Int32
	std.io.println( shapes.Hidden.value )
	return 0
endfunction

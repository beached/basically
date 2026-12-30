' EXPECT: error Everything in library outside is in a NAMESPACE
import outside

function Main( args as String[] ) as Int32
	std.io.println( 1 )
	return 0
endfunction

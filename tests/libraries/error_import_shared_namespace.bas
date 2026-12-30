' EXPECT: error kin.there is in library kin_b, which this file does not import
import kin_a
import uses_kin_b

function Main( _ as String[] ) as Int32
	std.io.println( kin.there( ) )
	return 0
endfunction

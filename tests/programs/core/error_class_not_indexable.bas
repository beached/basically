' EXPECT: error class Point has no operator [] taking 1 index
class Point
	var x = Int64( 0 )
endclass

function Main( args as String[] ) as Int32
	var p as Point
	return p[0] as Int32
endfunction

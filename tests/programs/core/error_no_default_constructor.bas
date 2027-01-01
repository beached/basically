' EXPECT: error var p needs a value, as class Pair has no constructor that takes no arguments
class Pair
	var a = Int32( 0 )

	function Pair( value as Int32 )
		a = value
	endfunction
endclass

function Main( args as String[] ) as Int32
	var p as Pair
	return 0
endfunction

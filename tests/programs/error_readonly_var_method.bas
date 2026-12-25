' EXPECT: error READONLY VAR p cannot be mutated
class Point
	var x = 0
	function move( dx as Int64 )
		x = x + dx
	endfunction
endclass

function Main( ) as Int32
	readonly var p = Point( )
	p.move( 5 )
	return 0
endfunction

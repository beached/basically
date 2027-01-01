' EXPECT: error a layout c class cannot have an invariant
class Pos layout c
	private var x = 0i32
	invariant( x >= 0 )
endclass

function Main( )
	var p = Pos( )
endfunction

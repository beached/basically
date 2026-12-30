' EXPECT: error a LAYOUT C class cannot have an Invariant
class Pos layout c
	private var x = 0i32
	Invariant( x >= 0 )
endclass

function Main( )
	var p = Pos( )
endfunction

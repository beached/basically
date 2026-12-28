' EXPECT: error Invariant requires member VAR n to be PRIVATE
class Box
	var n = 0
	Invariant( valid( ) )

	private function valid( ) as Boolean
		return n >= 0
	endfunction
endclass

function Main( )
	var b = Box( )
	b.n = -1
endfunction

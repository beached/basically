' EXPECT: error invariant requires member var n to be private
class Box
	var n = 0
	invariant( valid( ) )

	private function valid( ) as Boolean
		return n >= 0
	endfunction
endclass

function Main( )
	var b = Box( )
	b.n = -1
endfunction

' EXPECT: exit 0
' A VAR that the Invariant does not use can be PUBLIC
class Box
	var label = 0
	private var n = 0
	Invariant( n >= 0 )

	function value( ) as Int64
		return n
	endfunction
endclass

function Main( ) as Int32
	var b = Box( )
	b.label = -1
	return ( b.value( ) + b.label + 1 ) as Int32
endfunction

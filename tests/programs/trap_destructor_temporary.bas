' EXPECT: trap
' A temporary is destroyed at the end of its statement
class Guard
	var armed = false

	function Guard( a as Boolean )
		armed = a
	endfunction

	function ~Guard( )
		if armed then
			precondition_violation( )
		endif
	endfunction

	function Disarm( )
		armed = false
	endfunction
endclass

function Main( args as String[] ) as Int32
	var armed = Guard( true ).armed
	return 0
endfunction

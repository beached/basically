' EXPECT: trap
' BREAK destroys the objects of the scopes it leaves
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
	loop
		var g = Guard( true )
		break
	endloop
	return 0
endfunction

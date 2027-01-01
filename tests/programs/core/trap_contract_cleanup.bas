' EXPECT: trap
' MESSAGE: post( false ) failed in Fail
class Guard
	function ~Guard( )
		precondition_violation( "destroyed before Post" )
	endfunction
endclass

function Fail( )
	post( false )
	var g = Guard( )
	_ = g
endfunction

function Main( ) as Int32
	Fail( )
	return 0
endfunction

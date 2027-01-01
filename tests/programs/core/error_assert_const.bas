' EXPECT: error it reached a precondition violation: assert failure: n > 0: must be positive
function CheckPositive( n as Int32 ) as Int32
	std.assert( n > 0, "must be positive" )
	return n
endfunction

const Bad = CheckPositive( 0 )

function Main( ) as Int32
	return Bad
endfunction

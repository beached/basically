' EXPECT: error it reached a precondition violation: ensure failure: n > 0: got 0
function CheckPositive( n as Int32 ) as Int32
	std.ensure( n > 0, "got " + n as String )
	return n
endfunction

const Bad = CheckPositive( 0 )

function Main( ) as Int32
	return Bad
endfunction

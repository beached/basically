' EXPECT: error it reached a precondition violation: pre( n > 0 ) failed in Positive: must be positive
function Positive( n as Int32 ) as Int32
	pre( n > 0, "must be positive" )
	return n
endfunction

const bad = Positive( 0 )
function Main( args as String[] ) as Int32
	return bad
endfunction

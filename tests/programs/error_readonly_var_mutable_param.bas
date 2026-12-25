' EXPECT: error READONLY VAR x cannot be mutated
function Bump( n as Int64 mutable )
	n = n + 1
endfunction

function Main( ) as Int32
	readonly var x = 10
	Bump( x )
	return 0
endfunction

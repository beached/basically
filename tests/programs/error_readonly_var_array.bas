' EXPECT: error READONLY VAR a cannot be mutated
function Main( ) as Int32
	readonly var a = { 1, 2, 3 }
	a.append( 4 )
	return 0
endfunction

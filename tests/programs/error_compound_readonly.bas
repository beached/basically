' EXPECT: error readonly var x cannot be mutated
function Main( ) as Int32
	readonly var x = 10
	x += 5
	return 0
endfunction

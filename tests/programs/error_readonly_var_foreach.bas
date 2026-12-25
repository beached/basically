' EXPECT: error READONLY VAR a cannot be mutated
function Main( ) as Int32
	readonly var a = { 1, 2, 3 }
	foreach x in a
		x = 0
	next
	return 0
endfunction

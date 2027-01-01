' EXPECT: error readonly var n cannot be mutated
function Main( ) as Int32
	for readonly n = 0 to 10
		n += 1
	next
	return 0
endfunction

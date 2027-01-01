' EXPECT: error readonly foreach element v cannot be mutated
function Main( ) as Int32
	var items = { 1, 2, 3 }
	foreach readonly v in items
		v = 0
	next
	return 0
endfunction

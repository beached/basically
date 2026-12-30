' EXPECT: exit 45
function Main( ) as Int32
	var total = 0i32
	for i = 0 to 10
		total = total + i as Int32
	next
	return total
endfunction

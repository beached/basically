' EXPECT: exit 5
' TO CONST evaluates the bound once, so changing limit in the loop does not
' change how many times it runs
function Main( ) as Int32
	var limit = 5i32
	var count = 0i32
	for i = 0i32 to const limit
		limit = limit + 1
		count = count + 1
	next
	return count
endfunction

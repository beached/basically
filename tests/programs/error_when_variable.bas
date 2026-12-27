' EXPECT: error so it cannot use n, which is a variable
function Main( ) as Int32
	var n = 3
	when n > 1 then
		return 1
	endwhen
	return 0
endfunction

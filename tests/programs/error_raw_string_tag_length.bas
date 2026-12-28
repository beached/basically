' EXPECT: error has at most 16 characters
function Main( ) as Int32
	var s = R"0123456789abcdefg(x)0123456789abcdefg"
	return 0
endfunction

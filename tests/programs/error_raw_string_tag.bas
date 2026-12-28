' EXPECT: error A raw string literal starts with R
function Main( ) as Int32
	var s = R"a b(text)a b"
	return 0
endfunction

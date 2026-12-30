' EXPECT: error Unclosed raw string literal
function Main( ) as Int32
	var s = R"a(text)"
	return 0
endfunction

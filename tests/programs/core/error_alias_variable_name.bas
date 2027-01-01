' EXPECT: error T is already declared in this scope
function Main( ) as Int32
	var T = 1
	alias T = Int64
	_ = T
	return 0
endfunction

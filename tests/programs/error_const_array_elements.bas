' EXPECT: error CONST bad needs elements the compiler can work out
function Main( args as String[] ) as Int32
	var n = 2
	const bad = { 1, n }
	return 0
endfunction

' EXPECT: error CONST bad needs text the compiler can work out: literals, other String CONSTs, and + of them
function Main( args as String[] ) as Int32
	var s = "run"
	const bad = s + "x"
	return 0
endfunction

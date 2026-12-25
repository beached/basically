' EXPECT: error READONLY VAR a cannot be mutated
function Main( ) as Int32
	readonly var a = { 1, 2, 3 }
	var mv = a.mutable_view( )
	_ = mv
	return 0
endfunction

' EXPECT: error tail_return cannot pass a local variable to mutable parameter
function callee( x as Int64 mutable ) as Int64
	x += 1
	return x
endfunction

function caller( ) as Int64
	var local = 1
	tail_return callee( local )
endfunction

function Main( )
	_ = caller( )
endfunction

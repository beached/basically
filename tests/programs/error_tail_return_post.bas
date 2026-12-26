' EXPECT: error TAIL_RETURN cannot be used in a function with a Post contract
function callee( x as Int64 ) as Int64
	return x + 1
endfunction

function caller( x as Int64 ) as Int64
	Post( result > 0 )
	tail_return callee( x )
endfunction

function Main( )
	_ = caller( 1 )
endfunction

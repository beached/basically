' EXPECT: error tail_return cannot be combined with std.optimization.inline
function callee( x as Int64 ) as Int64
	return x
endfunction

function caller( x as Int64 ) as Int64
	tail_return std.optimization.inline( callee( x ) )
endfunction

function Main( )
	_ = caller( 1 )
endfunction

' EXPECT: error tail_return needs a call of a Basically function or method
function f( x as Int64 ) as Int64
	tail_return x + 1
endfunction

function Main( )
	_ = f( 1 )
endfunction

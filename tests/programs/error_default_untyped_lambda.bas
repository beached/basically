' EXPECT: error is or holds a lambda, so the parameter needs a type
function F( x, y = |a| a )
	_ = x
	return y( 2 )
endfunction

function Main( ) as Int32
	_ = F( 1 )
	return 0
endfunction

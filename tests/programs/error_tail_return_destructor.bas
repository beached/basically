' EXPECT: error needs destruction before returning
function callee( x as Int64 ) as Int64
	return x
endfunction

function caller( x as Int64 ) as Int64
	var s = "hello"
	tail_return callee( x + s.size( ) )
endfunction

function Main( )
	_ = caller( 1 )
endfunction

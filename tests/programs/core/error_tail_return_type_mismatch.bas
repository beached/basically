' EXPECT: error tail_return requires exact return type match
function callee( ) as Int32
	return 1
endfunction

function caller( ) as Int64
	tail_return callee( )
endfunction

function Main( )
	_ = caller( )
endfunction

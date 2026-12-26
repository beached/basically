' EXPECT: error TAIL_RETURN cannot be used inside a TRY block
function callee( x as Int64 ) as Int64
	return x
endfunction

function caller( x as Int64 ) as Int64
	try
		tail_return callee( x )
	catch
		return 0
	endtry
endfunction

function Main( )
	_ = caller( 1 )
endfunction

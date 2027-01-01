' EXPECT: error to both throw or neither throw
function callee( x as Int64 ) as Int64
	return x
endfunction

function caller( x as Int64 ) as Int64
	if x < 0 then
		throw "bad"
	endif
	tail_return callee( x )
endfunction

function Main( )
	try
		_ = caller( 1 )
	catch
	endtry
endfunction

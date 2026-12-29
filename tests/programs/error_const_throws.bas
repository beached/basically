' EXPECT: error CONST x cannot be worked out while compiling: it throws an error
class Bad
endclass

function First( n as Int64 ) as Int64
	if n > 5 then
		throw Bad( )
	endif
	return n
endfunction

const x = First( 10 )

function Use( ) as Int64
	return x
endfunction

const y = Use( )

function Main( ) as Int32
	return y as Int32
endfunction

' EXPECT: error cannot call 'MayFail' because it can throw
function MayFail( ) as Boolean
	throw ErrorType( "failed" )
	return true
endfunction

function F( )
	Post( MayFail( ) )
endfunction

function Main( )
	F( )
endfunction

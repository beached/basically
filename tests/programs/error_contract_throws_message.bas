' EXPECT: error cannot call 'Number' because it can throw
function Number( ) as Int64
	throw std.ErrorType( "failed" )
	return 1
endfunction

function F( x as Int64 )
	pre( x > 0, "bad {}", Number( ) )
endfunction

function Main( )
	F( 1 )
endfunction

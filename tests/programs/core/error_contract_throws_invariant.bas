' EXPECT: error cannot call 'MayFail' because it can throw
function MayFail( ) as Boolean
	throw std.ErrorType( "failed" )
	return true
endfunction

class Box
	private var n = 0
	invariant( MayFail( ) )
endclass

function Main( )
	var b = Box( )
endfunction

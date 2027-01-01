' EXPECT: error cannot call 'Check' because it can throw
function MayFail( ) as Boolean
	throw std.ErrorType( "failed" )
	return true
endfunction

function Check( ) as Boolean
	return MayFail( )
endfunction

class Box
	private var n = 0
	invariant( Check( ) )
endclass

function Main( )
	var b = Box( )
endfunction

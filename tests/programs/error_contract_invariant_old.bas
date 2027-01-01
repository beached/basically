' EXPECT: error old( ) can only be used in post
class Bad
	private var x = 0
	invariant( x = old( x ) )
endclass

function Main( args as String[] ) as Int32
	var b = Bad( )
	return 0
endfunction

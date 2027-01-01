' EXPECT: error invariant requires member var x to be private
class Bad
	var x = 0
	invariant( x >= 0 )
endclass

function Main( args as String[] ) as Int32
	var b = Bad( )
	return b.x as Int32
endfunction

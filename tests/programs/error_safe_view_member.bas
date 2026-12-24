' EXPECT: error cannot hold a View or a lambda that captures one
class Holder
	var v as View( of Int64[] )
endclass

function Main( ) as Int32
	return 0
endfunction

' EXPECT: error self can only be used in the functions of a class
function Main( args as String[] ) as Int32
	var f = function( ) self
	return 0
endfunction

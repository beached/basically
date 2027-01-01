' EXPECT: error In class Wrapped: the member variable file is a Handle, which is unsafe, so it must be private
class Wrapped
	var file as Handle
endclass

function Main( args as String[] ) as Int32
	return 0
endfunction

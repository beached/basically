' EXPECT: error IMPLICIT only applies to a constructor or OPERATOR AS

class Bad
	implicit function foo( ) as Int64
		return 1
	endfunction
endclass

function Main( ) as Int32
	return 0
endfunction

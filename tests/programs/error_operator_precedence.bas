' EXPECT: error An operator must have the same precedence everywhere it is defined
class V
endclass

class W
endclass

operator dot( a as V, b as V ) precedence 3 as Int64
	return 1
endoperator

operator dot( a as W, b as W ) precedence 5 as Int64
	return 1
endoperator

function Main( ) as Int32
	return 0
endfunction

' EXPECT: exit 0
' A generic class that a method only names, and nothing makes, has its members
' when compile-time evaluation generates code for the method
class Holder( of T )
	var x as T
endclass

class Box
	function pass( h as Holder( of Int64 ) ) as Holder( of Int64 )
		return h
	endfunction
endclass

function Main( )
endfunction

' EXPECT: error foreach over class Bag needs function size( ) as Int64 and operator []( index as Int64 )
class Bag
	operator []( index as Int64 ) as Int64
		return index
	endoperator
endclass

function Main( args as String[] ) as Int32
	var b as Bag
	foreach v in b
	next
	return 0
endfunction

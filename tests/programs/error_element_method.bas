' EXPECT: error A statement that changes an element of a variable cannot also pass that variable as MUTABLE
function Grow( values mutable ) as Int64
	values.resize( 100 )
	return 5
endfunction

class Item
	var value as Int64

	function Set( x as Int64 )
		value = x
	endfunction
endclass

function Main( ) as Int32
	var items = Item[1]
	items[0].Set( Grow( items ) )
	return 0
endfunction

' EXPECT: error READONLY member Item.id cannot be mutated outside its constructor
class Item
	readonly var id = 0
	function Item( v as Int64 )
		id = v
	endfunction
	function reset( )
		id = 0
	endfunction
endclass

function Main( ) as Int32
	var it = Item( 1 )
	it.reset( )
	return 0
endfunction

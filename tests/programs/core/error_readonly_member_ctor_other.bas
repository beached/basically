' EXPECT: error readonly member Item.id cannot be mutated outside its constructor
class Item
	readonly var id = 0
	function Item( other as Item mutable, v as Int64 )
		other.id = v
	endfunction
	function Item( v as Int64 )
		id = v
	endfunction
endclass

function Main( ) as Int32
	var a = Item( 1 )
	var b = Item( a, 99 )
	_ = b
	return 0
endfunction

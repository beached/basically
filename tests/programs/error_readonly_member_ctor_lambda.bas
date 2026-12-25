' EXPECT: error READONLY member Item.id cannot be mutated outside its constructor
class Item
	readonly var id = 0
	function Item( v as Int64 )
		var f = function( )
			id = v
		endfunction
		f( )
	endfunction
endclass

function Main( ) as Int32
	var a = Item( 1 )
	_ = a
	return 0
endfunction

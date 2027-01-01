' EXPECT: error A std.refl.block_items filter is a std.refl.Items, not Int64
import std.json

class P
	var x = 0
endclass

function Main( ) as Int32
	foreach item in std.refl.block_items( std.json.Mapping( of P ), 1 )
		std.io.println( item.name )
	next
	return 0
endfunction

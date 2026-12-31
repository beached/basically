' EXPECT: error std.refl.is_member_line requires an item from a FOREACH over std.refl.block_items
class Point
	var x = 1.5
endclass

function Main( ) as Int32
	foreach m in std.refl.members( Point )
		var line = std.refl.is_member_line( m )
	next
	return 0
endfunction

' EXPECT: error needs the class's members, which depend on the WHEN
class Node
	when std.refl.sizeof( Node ) > 4 then
		var value as Int64
	endwhen
endclass

function Main( ) as Int32
	var node as Node
	_ = node
	return 0
endfunction

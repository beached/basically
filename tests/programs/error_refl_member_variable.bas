' EXPECT: error In function Main: m stands for each member variable of a foreach over std.refl.members
class Point
	var x = 1.5
endclass

function Main( args as String[] ) as Int32
	var p as Point
	foreach m in std.refl.members( Point )
		var n = m
	next
	return 0
endfunction

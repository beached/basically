' EXPECT: error is not a generic CLASS
class Point
	var x = 0
endclass

function Main( ) as Int32
	const b = std.refl.is_instantiation_of( Int32, Point )
	return 0
endfunction

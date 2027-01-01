' EXPECT: error std.refl.nonexistent is not a reflection query
class Point
	var x = 1.5
endclass

function Main( args as String[] ) as Int32
	var p as Point
	var v = std.refl.nonexistent( p )
	return 0
endfunction

' EXPECT: error std.refl.has_member needs the member's name as text
class Point
	var x = 1.5
endclass

function Main( args as String[] ) as Int32
	var p as Point
	var name = "x"
	var v = std.refl.has_member( p, name )
	return 0
endfunction

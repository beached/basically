' EXPECT: error function Largest needs IsOrdered( T ), which is false for T = Point.  In function IsOrdered with T = Point:
class Point
	var x = 1
endclass

function IsOrdered( T as Type const ) as Boolean
	return std.refl.is_valid( std.refl.value( T ) < std.refl.value( T ) )
endfunction

function Largest( T as Type const, a as T ) as T where std.refl.is_copyable( T ) and IsOrdered( T )
	return a
endfunction

function Main( args as String[] ) as Int32
	var p as Point
	var x = Largest( Point, p )
	return 0
endfunction

' EXPECT: error Unknown type Point
' Inside its namespace too, a name needs its namespace
namespace geometry
	class Point
		var x = 0.0
	endclass

	function Origin( ) as Point
		var p as geometry.Point
		return p
	endfunction
endnamespace

function Main( args as String[] ) as Int32
	return 0
endfunction

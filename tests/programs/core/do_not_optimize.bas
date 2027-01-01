' EXPECT: exit 0
' OUTPUT: 3 a 2 7 true
' std.optimization.do_not_optimize takes any value, and changes nothing

class Point
	var x = 7
endclass

class Empty
endclass

function Main( ) as Int32
	var number = 3
	var text = "a"
	var list = { 1, 2 }
	var point as Point
	var flag = true
	std.optimization.do_not_optimize( number )
	std.optimization.do_not_optimize( text )
	std.optimization.do_not_optimize( list )
	std.optimization.do_not_optimize( point )
	std.optimization.do_not_optimize( flag )
	std.optimization.do_not_optimize( Empty( ) )
	std.optimization.do_not_optimize( number * 2 )
	std.io.println( "{} {} {} {} {}", number, text, list.size( ), point.x, flag )
	return 0
endfunction

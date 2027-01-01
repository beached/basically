' EXPECT: error In class Line: the member variable start is a Point, which C does not have.  class Line is layout c
' A class inside a LAYOUT C class needs LAYOUT C too
class Point
	var x = 0
endclass

class Line layout c
	var start as Point
endclass

function Main( args as String[] ) as Int32
	return 0
endfunction

' EXPECT: exit 0
' OUTPUT: 1 2 10 20
' OUTPUT: 3 100 7
' OUTPUT: 1 2 30
' OUTPUT: 5 6

' global.Name is the Name at the top level, whatever nearer name hides it
class Point
	var n = 1
endclass

class Holder( of T )
	var n = 30
endclass

const limit = 100

function value( ) as Int64
	return 10
endfunction

namespace ns
	class Bar
		var n = 7
	endclass

	function value( ) as Int64
		return 5
	endfunction
endnamespace

namespace geo
	class Point
		var n = 2
	endclass

	namespace ns
	endnamespace

	class Holder( of T )
		var n = 2
	endclass

	const limit = 3

	function value( ) as Int64
		return 20
	endfunction

	function run( )
		var a as global.Point
		var b as Point
		std.io.dumpln( " ", a.n, b.n, global.value( ), value( ) )
		std.io.dumpln( " ", limit, global.limit, global.ns.Bar( ).n )
		var c = global.Point( )
		var d = global.Holder( of Int64 )( )
		var e = Holder( of Int64 )( )
		std.io.dumpln( " ", c.n, e.n, d.n )
	endfunction
endnamespace

class Counter
	' A member hides the top level function of its name
	function value( ) as Int64
		return 6
	endfunction

	function both( )
		std.io.dumpln( " ", global.ns.value( ), value( ) )
	endfunction

	function top( ) as Int64
		var limit = 4
		return global.value( ) + global.limit + limit
	endfunction
endclass

function Main( ) as global.Int32
	geo.run( )
	Counter( ).both( )
	if Counter( ).top( ) <> 114 then
		return 1
	endif
	var s as global.String
	_ = s
	return 0
endfunction

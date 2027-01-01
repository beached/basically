' EXPECT: error Dispatch table handler 1 parameter 1 has type BoxB, expected BoxA
class BoxA
	var v as Int64
	function BoxA( x as Int64 )
		v = x
	endfunction
endclass

class BoxB
	var v as Int64
	function BoxB( x as Int64 )
		v = x
	endfunction
endclass

class Dual
	var v as Int64
	function Dual( x as Int64 )
		v = x
	endfunction
	implicit operator as BoxA
		return BoxA( v )
	endoperator
	implicit operator as BoxB
		return BoxB( v )
	endoperator
endclass

function Main( ) as Int32
	var d = std.make_dispatch_table(
		macro( a as BoxA ) as Int64
			return a.v
		endmacro,
		macro( b as BoxB ) as Int64
			return b.v
		endmacro
	)
	return d( 0, Dual( 5 ) ) as Int32
endfunction

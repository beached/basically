' EXPECT: trap
' MESSAGE: bad value -3
class Box
	private var n = 0
	invariant( n >= 0, "bad value {}", n )

	function update( )
		n = -1
		if value( ) <> -1 then
			n = -2
			return
		endif
		set( -3 )
		n = 1
	endfunction

	function set( x as Int64 )
		n = x
	endfunction

	function value( ) as Int64
		return n
	endfunction
endclass

function Main( ) as Int32
	var b = Box( )
	b.set( -3 )
	return 0
endfunction

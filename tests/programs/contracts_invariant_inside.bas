' EXPECT: exit 0
' The Invariant can be false inside the class, also across the calls that a
' method makes on its own object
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
	b.update( )
	if b.value( ) <> 1 then
		return 1
	endif
	return 0
endfunction

' EXPECT: trap
' MESSAGE: bad value -1
class Box
	private var values = { 0, 0 } as Int64[]
	invariant( values[0] >= 0, "bad value {}", values[0] )

	function update( )
		var view = values.mutable_view( 0, 2 )
		view[0] = -1
	endfunction
endclass

function Main( ) as Int32
	var b = Box( )
	b.update( )
	return 0
endfunction

' EXPECT: error READONLY VAR b cannot be mutated
class Box
	private var values = { 0, 0 } as Int64[]

	function update( )
		var view = values.mutable_view( 0, 2 )
		view[0] = -1
	endfunction
endclass

function Main( )
	readonly var b = Box( )
	b.update( )
endfunction

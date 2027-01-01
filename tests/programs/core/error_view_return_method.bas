' EXPECT: error A View or a value that holds one cannot be returned from a function
class Box
	private var values = { 0, 0 } as Int64[]

	function items( ) as MutableView( of Int64[] )
		var other = Int64[2]
		return other.mutable_view( 0, 2 )
	endfunction
endclass

function Main( )
endfunction

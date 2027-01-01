' EXPECT: error @annotations are for customize blocks, not a customizable class
class Tag
endclass

customizable class H( of T )
	@Tag( )
	var count = 0
endclass

function Main( ) as Int32
	return 0
endfunction

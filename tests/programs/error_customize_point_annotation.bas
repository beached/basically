' EXPECT: error @annotations are for CUSTOMIZE blocks, not a CUSTOMIZABLE CLASS
class Tag
endclass

customizable class H( of T )
	@Tag( )
	var count = 0
endclass

function Main( ) as Int32
	return 0
endfunction

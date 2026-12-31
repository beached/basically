' EXPECT: error C does not declare count, so its functions cannot use it
customizable class C( of T )
	function inc( )
		count = count + 1
	endfunction
endclass

customize C( of String )
	private var count = 0
endcustomize

function Main( ) as Int32
	var c as C( of String )
	c.inc( )
	return 0
endfunction

' EXPECT: error does not declare helper, so its functions cannot use it
customizable class Ask( of T )
	function direct( ) as String
		return helper( )
	endfunction
endclass

class Thing
endclass

customize Ask( of Thing )
	private function helper( ) as String
		return "block"
	endfunction
endcustomize

function Main( ) as Int32
	var a as Ask( of Thing )
	std.io.println( a.direct( ) )
	return 0
endfunction

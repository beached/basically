' EXPECT: error hash does not match its declaration in H: parameter 1 (value) is not Int64
customizable class H( of T )
	function hash( value as T ) as UInt64
endclass

customize H( of Int64 )
	function hash( value as String ) as UInt64
		return 0
	endfunction
endcustomize

function Main( ) as Int32
	return 0
endfunction

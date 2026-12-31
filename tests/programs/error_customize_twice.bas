' EXPECT: error H( of Int64 ) is customized twice
customizable class H( of T )
	function hash( value as T ) as UInt64
endclass

customize H( of Int64 )
	function hash( value as Int64 ) as UInt64
		return std.hash( value )
	endfunction
endcustomize

customize H( of Int64 )
	function hash( value as Int64 ) as UInt64
		return std.hash( value )
	endfunction
endcustomize

function Main( ) as Int32
	return 0
endfunction

' EXPECT: error the function hash is missing
customizable class H( of T )
	function hash( value as T ) as UInt64
endclass

customize H( of Int64 )

endcustomize

function Main( ) as Int32
	return 0
endfunction

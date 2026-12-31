' EXPECT: error H( of Int64 ) has no CUSTOMIZE block, which it needs for the function hash
customizable class H( of T )
	function hash( value as T ) as UInt64
endclass

function Main( ) as Int32
	var h as H( of Int64 )
	_ = h
	return 0
endfunction

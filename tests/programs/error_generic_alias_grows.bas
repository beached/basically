' EXPECT: error ALIAS X uses itself with ever more types
alias X( of T ) = X( of T[] )

function Main( ) as Int32
	var value as X( of Int64 )
	_ = value
	return 0
endfunction

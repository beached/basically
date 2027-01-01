' EXPECT: error alias X stands for itself
alias X( of T ) = X( of T )

function Main( ) as Int32
	var value as X( of Int64 )
	_ = value
	return 0
endfunction

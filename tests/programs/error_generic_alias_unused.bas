' EXPECT: error ALIAS X: T is not used in what it stands for
alias X( of T ) = Int64

function Main( ) as Int32
	var value as X( of Int64 )
	_ = value
	return 0
endfunction

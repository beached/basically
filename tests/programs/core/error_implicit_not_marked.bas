' EXPECT: error needs Int64 but has ExplicitOnly

class ExplicitOnly
	var x = 0
	operator as Int64
		return x
	endoperator
endclass

function TakeInt( n as Int64 ) as Int64
	return n
endfunction

function Main( ) as Int32
	var e = ExplicitOnly( )
	_ = TakeInt( e )
	return 0
endfunction

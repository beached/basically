' EXPECT: error as OPERATOR () of Counter changes it
class Counter
	var total = 0 as Int64

	operator ()( )
		total = total + 1
	endoperator
endclass

function Main( ) as Int32
	var f = std.Function( of function( ) )( Counter( ) )
	f( )
	return 0
endfunction

' EXPECT: trap
' MESSAGE: function_value_pre.bas:13: Pre( x % 2 = 0 ) failed
class Even
	operator ()( x as Int64 ) as Int64
		Pre( x % 2 = 0 )
		return x
	endoperator
endclass

function Main( ) as Int32
	var f = std.Function( of function( Int64 ) as Int64 )( Even( ) )
	_ = f( 4 )
	_ = f( 3 )
	return 0
endfunction

' EXPECT: error cannot hold a lambda at line 4, which gives std.String

function Main( ) as Int32
	_ = std.Function( of function( Int64 ) as Int64 )( function( x ) "no" )
	return 0
endfunction

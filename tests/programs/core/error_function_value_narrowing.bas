' EXPECT: error cannot hold Narrow: Argument 1 of Narrow needs Int8 but has Int64
function Narrow( x as Int8 ) as Int64
	return x
endfunction

function Main( ) as Int32
	_ = std.Function( of function( Int64 ) as Int64 )( Narrow )
	return 0
endfunction

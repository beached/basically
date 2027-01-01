' EXPECT: error a std.Function cannot be a constant
function Triple( x as Int64 ) as Int64
	return x * 3
endfunction

const named = std.Function( of function( Int64 ) as Int64 )( Triple )

function Main( ) as Int32
	_ = named( 2 )
	return 0
endfunction

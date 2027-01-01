' EXPECT: error old( ) cannot read Result
function Bad( x as Int64 ) as Int64
	post( Result = old( Result ) )
	return x
endfunction

function Main( args as String[] ) as Int32
	return Bad( 1 ) as Int32
endfunction

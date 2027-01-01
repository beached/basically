' EXPECT: error readonly parameter values cannot be mutated
function F( readonly values )
	values.append( 2 )
endfunction

function Main( ) as Int32
	var a = { 1 } as Int64[]
	F( a )
	return 0
endfunction

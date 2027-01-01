' EXPECT: error A readonly parameter cannot be mutable
function F( readonly values as Int64[] mutable )
endfunction

function Main( ) as Int32
	var a = { 1 } as Int64[]
	F( a )
	return 0
endfunction

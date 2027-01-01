' EXPECT: error readonly var x cannot be mutated
function Main( ) as Int32
	readonly var x = 10
	var f = function( )
		x = 20
	endfunction
	f( )
	return 0
endfunction

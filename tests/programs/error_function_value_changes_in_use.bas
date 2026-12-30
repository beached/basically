' EXPECT: error The lambda at line 8 changes all while the function it is called by uses it
alias Action = std.Function( of function( ) )

function Main( ) as Int32
	var all as Action[]
	var count = 0
	all.append( function( ) count = count + 1 )
	all.append( function( ) all.clear( ) )
	all[1]( )
	return 0
endfunction

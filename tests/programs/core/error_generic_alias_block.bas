' EXPECT: error alias X: only one at the top level or in a namespace can have ( of ... )
function Main( ) as Int32
	alias X( of T ) = T[]
	return 0
endfunction

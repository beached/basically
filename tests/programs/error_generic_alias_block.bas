' EXPECT: error ALIAS X: only one at the top level or in a NAMESPACE can have ( of ... )
function Main( ) as Int32
	alias X( of T ) = T[]
	return 0
endfunction

' EXPECT: trap
function Main( args as String[] ) as Int32
	var o as Optional( of Int32 )
	return o.Value( )
endfunction

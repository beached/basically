' EXPECT: trap
function Main( args as String[] ) as Int32
	var o as std.Box( of Int32 )
	return o.value( )
endfunction

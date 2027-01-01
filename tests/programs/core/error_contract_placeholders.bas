' EXPECT: error pre and post message has 2 placeholders for 1 arguments
function Bad( n as Int32 ) as Int32
	pre( n > 0, "bad {} and {}", n )
	return n
endfunction

function Main( args as String[] ) as Int32
	return Bad( 1 )
endfunction

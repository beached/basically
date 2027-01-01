' EXPECT: error A Handle can only be used in an unsafe function
declare function tmpfile lib "c" ( ) as Handle

function Main( args as String[] ) as Int32
	var h as Handle
	return 0
endfunction

' EXPECT: error throw without a value is only allowed inside a catch
function Main( args as String[] ) as Int32
	throw
	return 0
endfunction

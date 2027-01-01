' EXPECT: error A finally cannot return, or break or continue out of it, as it also runs while an error leaves
function Main( args as String[] ) as Int32
	try
		throw 1
	finally
		return 0
	endtry
endfunction

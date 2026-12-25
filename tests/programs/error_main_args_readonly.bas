' EXPECT: error Main's parameter args is READONLY and cannot be mutated
function Main( args as String[] ) as Int32
	args.append( "extra" )
	return 0
endfunction

' EXPECT: error Main's parameter args is readonly and cannot be mutated
function Main( args as String[] ) as Int32
	if args.size( ) > 0 then
		args[0] = "changed"
	endif
	return 0
endfunction

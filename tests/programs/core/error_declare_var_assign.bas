' EXPECT: error Only a variable, or a member of one, can be assigned to
declare var optind lib "c" as Int32

unsafe function Main( ) as Int32
	optind = 2
	return 0
endfunction

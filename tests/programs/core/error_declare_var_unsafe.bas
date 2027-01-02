' EXPECT: error optind is a lib variable
declare var optind lib "c" as Int32

function Main( ) as Int32
	return optind - 1
endfunction

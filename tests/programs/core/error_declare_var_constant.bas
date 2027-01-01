' EXPECT: error it reads the lib variable optind
declare var optind lib "c" as Int32

unsafe function Index( ) as Int32
	return optind
endfunction

const x = Index( )

function Main( ) as Int32
	return x
endfunction

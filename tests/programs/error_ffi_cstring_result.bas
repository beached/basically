' EXPECT: error DECLARE FUNCTION getenv: CString results are not supported yet
declare function getenv lib "c" ( name as CString ) as CString

function Main( args as String[] ) as Int32
	return 0
endfunction

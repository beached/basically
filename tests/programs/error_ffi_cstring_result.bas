' EXPECT: error DECLARE FUNCTION getenv: CString results are not supported yet
DECLARE FUNCTION getenv LIB "c" ( name AS CString ) AS CString

FUNCTION Main( args AS String[] ) AS Int32
	RETURN 0
ENDFUNCTION

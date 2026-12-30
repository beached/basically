' EXPECT: error DECLARE FUNCTION puts: the parameter text is a std.String, which cannot be passed to a LIB function.  Use std.CString
declare function puts lib "c" ( text as String ) as Int32

function Main( args as String[] ) as Int32
	return 0
endfunction

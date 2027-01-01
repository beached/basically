' EXPECT: error declare function puts: the parameter text is a std.String, which cannot be passed to a lib function.  Use std.CString
declare function puts lib "c" ( text as String ) as Int32

function Main( args as String[] ) as Int32
	return 0
endfunction

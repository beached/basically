' EXPECT: error declare function gethostname: the mutable std.CString name needs capacity and the parameter with the number of units C can write
declare function gethostname lib "c" ( name as std.CString mutable, size as UInt64 ) as Int32

function Main( args as String[] ) as Int32
	return 0
endfunction

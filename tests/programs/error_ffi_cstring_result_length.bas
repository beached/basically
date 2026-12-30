' EXPECT: error DECLARE FUNCTION strdup: a std.CString result ends at its 0, so it has no LENGTH
declare function strdup lib "c" ( text as std.CString, count as UInt64 ) as std.CString length count

function Main( args as String[] ) as Int32
	return 0
endfunction

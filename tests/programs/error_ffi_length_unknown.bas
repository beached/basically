' EXPECT: error declare function write: there is no parameter size to be the length of text
declare function write lib "c" ( fd as Int32, text as std.CString length size, count as UInt64 ) as Int64

function Main( args as String[] ) as Int32
	return 0
endfunction

' EXPECT: error Main must be function Main( ) or function Main( args as String[] / std.CString[] ), returning nothing or a type implicitly convertible to Int32
function Main( count as Int64 ) as Int32
	return 0
endfunction

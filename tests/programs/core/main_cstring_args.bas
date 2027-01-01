' EXPECT: exit 0
' OUTPUT: true
' OUTPUT: true
' OUTPUT: true
function Main( args as std.CString[] )
	std.io.println( args.size( ) >= 1 )
	std.io.println( args[0].size( ) > 0 )
	' Implicit CString -> CStringView conversion into std.io.file_exists
	std.io.println( std.io.file_exists( args[0] ) )
	return 0
endfunction

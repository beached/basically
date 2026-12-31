' EXPECT: exit 1
' MESSAGE: heap-buffer-overflow
' Reads past the end of an array's memory through a Handle
unsafe function Main( ) as Int32
	var values as Int64[]
	values.resize( 4 )
	var copy as Int64[]
	std.copy_from_handle( std.sys.to_handle( std.sys.address( values ) ), 8, copy )
	std.io.println( copy[7] )
	return 0
endfunction

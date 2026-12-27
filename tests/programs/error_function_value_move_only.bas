' EXPECT: error cannot be copied, so a std.Function( of function( ) ) cannot hold it
function Main( ) as Int32
	var log = std.io.open_write( "unused" )
	var f = std.Function( of function( ) )( function( ) log.write_line( "a" ) )
	f( )
	return 0
endfunction

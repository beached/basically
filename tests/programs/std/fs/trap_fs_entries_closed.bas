' EXPECT: trap
' A directory listing that was closed cannot be asked for more
import std.fs

function Main( ) as Int32
	var range = std.fs.entries( "." )
	range.close( )
	_ = range.has_more( )
	return 0
endfunction

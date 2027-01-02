' EXPECT: trap
' A destructor cannot throw, so what was written and cannot reach the file stops
' the program.  /dev/full is Linux's file that has no room
function Main( ) as Int32
	var f = std.io.open_write( "/dev/full" )
	f.write( "text" )
	return 0
endfunction

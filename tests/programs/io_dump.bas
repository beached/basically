' EXPECT: exit 0
' std.io.dump and std.io.dumpln, and those of File and StandardStream
' OUTPUT: 1, 2.5, three, true
' OUTPUT: alone
' OUTPUT: 
' OUTPUT: a{}b{{}}c
' OUTPUT: {1, 2} | Point { x = 1, y = 2 } | 0a
' OUTPUT: 123
' OUTPUT: x-y
' OUTPUT: 4, 5, 6
' OUTPUT: 
' OUTPUT: 7:8:9
' OUTPUT: 
' OUTPUT: end

' The file's name has the process id in it, as the test can run more than once
' at the same time
declare function getpid lib "c" ( ) as Int32

class Point
	var x = 1
	var y = 2
endclass

unsafe function Main( ) as Int32
	std.io.dumpln( ", ", 1, 2.5, "three", true )
	std.io.dumpln( ", ", "alone" )
	std.io.dumpln( ", " )
	std.io.dump( ", " )
	std.io.dumpln( "{}", "a", "b{{}}c" )
	std.io.dumpln( " | ", { 1, 2 }, Point( ), 10 as UInt8 as Byte )
	std.io.dumpln( "", 1, 2, 3 )

	std.io.dump( "-", "x", "y" )
	std.io.println( )

	std.io.out.dump( ", ", 4, 5, 6 )
	std.io.out.println( )
	std.io.out.dumpln( ", " )

	var path = "basically_io_dump_" + getpid( ) as String + ".txt"
	scope
		var file = std.io.open_write( path )
		file.dump( ":", 7, 8 )
		file.dumpln( ":", "", 9 )
		file.dumpln( ":" )
	endscope
	std.io.print( std.io.read_text( path ) )
	std.io.delete_file( path )

	std.io.dumpln( ", ", "end" )
	return 0
endfunction

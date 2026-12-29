' EXPECT: error std.io.MappedFile cannot be copied, as its member map cannot be copied
' Two objects would give the same memory back
function Main( args as String[] ) as Int32
	var f = std.io.MappedFile( "any.txt" )
	var g = f
	std.io.dumpln( " ", f.size( ), g.size( ) )
	return 0
endfunction

' EXPECT: error std.io.File.PrintLn
' A mistake in a known format is a compile error that names the function
function Main( args as String[] ) as Int32
	var f = std.io.OpenWrite( "/dev/null" )
	f.PrintLn( "{} {}", 1 )
	return 0
endfunction

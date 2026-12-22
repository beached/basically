' EXPECT: trap
' File.PrintLn checks its format when the program runs, as member functions
' cannot have CONST parameters yet.  A mistake is a precondition violation
function Main( args as String[] ) as Int32
	var f = std.io.OpenWrite( "/dev/null" )
	f.PrintLn( "{} {}", 1 )
	return 0
endfunction

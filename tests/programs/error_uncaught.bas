' EXPECT: exit 1
' OUTPUT: before
' OUTPUT: destroyed
' An error that escapes Main ends the program with exit code 1, after the
' destructors run.  It prints the error's type and Message( ) to standard error
class Tracked
	function ~Tracked( )
		std.io.PrintLn( "destroyed" )
	endfunction
endclass

function Fail( )
	throw ErrorType( "it went wrong" )
endfunction

function Main( args as String[] ) as Int32
	var t as Tracked
	std.io.PrintLn( "before" )
	Fail( )
	std.io.PrintLn( "never" )
	return 0
endfunction

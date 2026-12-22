' EXPECT: trap
' When the program runs, std.CompileError is a precondition violation
function Main( args as String[] ) as Int32
	if args.Size( ) < 100 then
		std.CompileError( "too few arguments" )
	endif
	return 0
endfunction

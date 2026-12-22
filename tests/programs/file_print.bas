' EXPECT: exit 0
' OUTPUT: 42 {1, 2} Point { x = 1, y = 2.5 }
' OUTPUT: literal {braces} stay
' OUTPUT: 
' OUTPUT: [   7] 3.14 a
' OUTPUT: made 5
' OUTPUT: no new line
' File.Print and File.PrintLn: the same as std.io's, but written to a file
alias io = std.io

declare function getpid lib "c" ( ) as Int32

class Point
	var x = 1
	var y = 2.5
endclass

unsafe function TestPath( ) as String
	return "basically_file_print_" + getpid( ) as String + ".txt"
endfunction

function Main( args as String[] ) as Int32
	var path = TestPath( )
	var f = io.OpenWrite( path )
	f.Print( 42 )
	f.Print( " {} ", { 1, 2 } )
	f.PrintLn( Point( ) )
	' One argument is not a format
	f.PrintLn( "literal {braces} stay" )
	f.PrintLn( )
	f.PrintLn( "[{:>4}] {:.2} {}", 7, 3.14159, "a" )
	' A format made when the program runs
	var format = "made "
	format.Append( "{}" )
	f.PrintLn( format, 5 )
	f.Print( "no new line" )
	f.Close( )
	var text = io.ReadText( path )
	io.DeleteFile( path )
	io.PrintLn( text )
	return 0
endfunction

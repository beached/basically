' EXPECT: exit 0
' OUTPUT: at 5
' OUTPUT: moved at 5
' OUTPUT: made at 3
' OUTPUT: closed
' OUTPUT: in array at 2
' OUTPUT: in array at 4
' OUTPUT: closed early
' OUTPUT: copy at 0
' OUTPUT: original at 0
' OUTPUT: closed
' OUTPUT: closed
' OUTPUT: closed
' OUTPUT: closed
' A class holding a Handle can be moved but not copied.  Each file is closed
' exactly once
declare function tmpfile lib "c" ( ) as Handle
declare function fputs lib "c" ( text as CString, file as Handle ) as Int32
declare function ftell lib "c" ( file as Handle ) as Int64
declare function fclose lib "c" ( file as Handle ) as Int32

class TempFile
	private var file as Handle
	unsafe function TempFile( )
		file = tmpfile( )
		if IsNull( file ) then
			PreconditionViolation( )
		endif
	endfunction
	unsafe function ~TempFile( )
		if not IsNull( file ) then
			fclose( file )
			std.io.PrintLn( "closed" )
		endif
	endfunction
	unsafe function Write( text as String )
		fputs( text, file )
	endfunction
	unsafe function Position( ) as Int64
		return ftell( file )
	endfunction
	' Takes the Handle, leaving a null one for the destructor
	unsafe function Close( )
		var h = Take( file )
		fclose( h )
		std.io.PrintLn( "closed early" )
	endfunction
endclass

' Can be copied, as it says how: a new file
class Copyable
	private var file as Handle
	unsafe function Copyable( )
		file = tmpfile( )
	endfunction
	unsafe function Copyable( other as Copyable )
		file = tmpfile( )
	endfunction
	unsafe function ~Copyable( )
		fclose( file )
		std.io.PrintLn( "closed" )
	endfunction
	unsafe function Position( ) as Int64
		return ftell( file )
	endfunction
endclass

' Read-only: no copy
function Report( prefix as String, f as TempFile )
	std.io.PrintLn( prefix + "at " + f.Position( ) as String )
endfunction

' Built where the caller wants it
function Make( text as String ) as TempFile
	var f = TempFile( )
	f.Write( text )
	return f
endfunction

' Destroyed when it ends
function Scoped( )
	var made = Make( "abc" )
	Report( "made ", made )
endfunction

function Main( args as String[] ) as Int32
	var a = TempFile( )
	a.Write( "hello" )
	Report( "", a )
	var b = a
	Report( "moved ", b )
	Scoped( )
	var all as TempFile[]
	all.Append( Make( "xy" ) )
	var later = Make( "abcd" )
	all.Append( later )
	foreach f in all
		Report( "in array ", f )
	next
	all[0].Close( )
	var one = Copyable( )
	var two = one
	std.io.PrintLn( "copy at " + two.Position( ) as String )
	std.io.PrintLn( "original at " + one.Position( ) as String )
	return 0
endfunction

' EXPECT: error In Main: TempFile cannot be copied, as its member file is a Handle.  An element is not moved; Take( ) moves it out
declare function tmpfile lib "c" ( ) as Handle
declare function fclose lib "c" ( file as Handle ) as Int32

class TempFile
	private var file as Handle
	unsafe function TempFile( )
		file = tmpfile( )
	endfunction
	unsafe function ~TempFile( )
		fclose( file )
	endfunction
	unsafe function IsOpen( ) as Boolean
		return not IsNull( file )
	endfunction
endclass

function Main( args as String[] ) as Int32
	var all as TempFile[]
	all.Append( TempFile( ) )
	var first = all[0]
	return 0
endfunction

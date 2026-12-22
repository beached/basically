' EXPECT: error In Main: TempFile cannot be copied, as its member file is a Handle.  a is used again later, so it is not moved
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
	var a = TempFile( )
	var b = a
	if a.IsOpen( ) then
		return 1
	endif
	return 0
endfunction

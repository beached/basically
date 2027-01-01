' EXPECT: error function std.Optional( of R ).value needs std.refl.is_copyable( T )
class R
	private var h as Handle
endclass

function Main( args as String[] ) as Int32
	var o = std.some( R( ) )
	var v = o.value( )
	return 0
endfunction

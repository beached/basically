' EXPECT: error FUNCTION Optional( of R ).Value needs std.refl.copyable( T )
class R
	private var h as Handle
endclass
function Main( args as String[] ) as Int32
	var o = std.Some( R( ) )
	var v = o.Value( )
	return 0
endfunction

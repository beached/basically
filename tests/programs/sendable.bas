' EXPECT: exit 0
' OUTPUT: TRUETRUEFALSEFALSEFALSETRUE
' OUTPUT: TRUEFALSE
' OUTPUT: FALSETRUE
' What can be given to another thread
class Res
	private var h as Handle
	var id = 0 as Int32
	unsafe function Res( n as Int32 )
		id = n
	endfunction
	function ~Res( )
		if id > 0 then
			std.io.println( "free " + id as String )
		endif
	endfunction
endclass
class Shared
	private var h as Handle
	unsafe function Shared( )
	endfunction
	unsafe function Shared( other as Shared )
	endfunction
endclass
class Has
	var s as Shared[]
endclass
function Main( args as String[] ) as Int32
	var r = Res( 0 )
	var s = Shared( )
	var a = function( ) as Int32
		return r.id
	endfunction
	var b = function( )
		var x = s
	endfunction
	std.io.println( std.refl.sendable( String ) as String + std.refl.sendable( Res ) as String + std.refl.sendable( Shared ) as String + std.refl.sendable( Has ) as String + std.refl.sendable( Handle ) as String + std.refl.sendable( Optional( of Res )[] ) as String )
	std.io.println( std.refl.sendable( std.refl.typeof( a ) ) as String + std.refl.sendable( std.refl.typeof( b ) ) as String )
	std.io.println( std.refl.copyable( std.refl.typeof( a ) ) as String + std.refl.copyable( std.refl.typeof( b ) ) as String )
	return 0
endfunction

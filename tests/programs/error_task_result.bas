' EXPECT: error needs std.refl.sendable( std.refl.typeof( work( ) ) ), which is FALSE
class Shared
	private var h as Handle
	var n = 1
	unsafe function Shared( )
	endfunction
	unsafe function Shared( other as Shared )
	endfunction
endclass
function Main( args as String[] ) as Int32
	var t = std.task.Run( function( ) as Shared
		return Shared( )
	endfunction )
	return 0
endfunction

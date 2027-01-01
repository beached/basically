' EXPECT: error owner is used again later, so it is not moved
' FLAGS: --allow-reserved
declare function malloc lib "c" ( size as UInt64 ) as Handle

class Owner
	private var memory as Handle
	var id = 0
endclass

unsafe function Main( ) as Int32
	var at = malloc( 64 )
	var owner as Owner
	__MoveToHandle( at, owner )
	std.io.println( owner.id )
	return 0
endfunction

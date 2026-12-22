' EXPECT: exit 0
' OUTPUT: TRUEFALSE
' UNSAFE SENDABLE does not speak for the types of a generic class
class Raw
	private var h as Handle
	unsafe function Raw( )
	endfunction
	unsafe function Raw( other as Raw )
	endfunction
endclass
class Holder( of T ) unsafe sendable
	private var h as Handle
	var item as T
	unsafe function Holder( )
	endfunction
	unsafe function Holder( other as Holder( of T ) )
	endfunction
endclass
function Main( args as String[] ) as Int32
	std.io.println( std.refl.sendable( Holder( of Int64 ) ) as String + std.refl.sendable( Holder( of Raw ) ) as String )
	return 0
endfunction

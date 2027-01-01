' EXPECT: exit 0
' OUTPUT: 3 3 7 5 9
' A lambda has the access of where it is written, so in a class it can use what
' is private there, also when it is in another lambda
class Box
	private const extra = 2
	private var size = 3

	private function twice( ) as Int64
		return size * 2
	endfunction

	function read( ) as Int64
		var get = function( )
			return size
		endfunction
		return get( )
	endfunction

	function nested( ) as Int64
		var outer = function( )
			var inner = function( )
				return self.size
			endfunction
			return inner( )
		endfunction
		return outer( )
	endfunction

	function call( ) as Int64
		var get = function( )
			return self.twice( ) + 1
		endfunction
		return get( )
	endfunction

	function constant( ) as Int64
		var get = function( )
			return extra + Box.extra + 1
		endfunction
		return get( )
	endfunction

	function other( readonly from as Box ) as Int64
		var get = function( )
			return from.twice( ) + from.size
		endfunction
		return get( )
	endfunction
endclass

function Main( _ as String[] ) as Int32
	var box = Box( )
	std.io.println( "{} {} {} {} {}", box.read( ), box.nested( ), box.call( ), box.constant( ), box.other( Box( ) ) )
	return 0
endfunction

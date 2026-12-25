' EXPECT: error worked out while compiling
class Tag
	var v as Int64
	function Tag( v as Int64 )
		self.v = v
	endfunction
endclass

function Bad( ) as Int64
	std.io.println( "side effect" )
	return 1
endfunction

class Foo
	@Tag( Bad( ) )
	var x = 1
endclass

function Main( ) as Int32
	return 0
endfunction

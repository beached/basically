' EXPECT: exit 0
' OUTPUT: 6 7 7.5 ab
' OUTPUT: 3 13 s 4
' OUTPUT: 11 3 hi!
function Add( x, y = 1 )
	return x + y
endfunction

function Join( x, y = "b" )
	return x + y
endfunction

function Show( x, y = 3 )
	_ = x
	return y
endfunction

function Only( y = 4 )
	return y
endfunction

function Where( x, y = 10 ) where std.refl.typeof( y ) is Int64
	return x + y
endfunction

class Box
	public var n as Int64

	function Plus( amount = 1 )
		return self.n + amount
	endfunction
endclass

function Main( ) as Int32
	var narrow = 6 as Int32
	std.io.dumpln( " ", Add( 5 ), Add( 5, 2 ), Add( 5.0, 2.5 ), Join( "a" ) )
	std.io.dumpln( " ", Show( 1 ), Show( 1, 13 ), Show( 1, "s" ), Only( ) )

	var twice = |x, y = 1| x + y
	var box = Box( 2 )
	var word = function( x, mark = "!" ) x + mark
	std.io.dumpln( " ", Where( 1 ), box.Plus( ), word( "hi" ) )
	_ = twice( 1 )
	_ = twice( 1, narrow )
	return 0
endfunction

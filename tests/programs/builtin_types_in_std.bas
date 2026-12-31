' EXPECT: exit 0
' OUTPUT: 5 6 7 true 2147483647 -128
' OUTPUT: 4 2.5 9
' OUTPUT: ok 1 8

' The built in types are in std, and are also global, so std.Int64 is Int64
' wherever it is written.  A nearer name can hide the global one only
namespace app
	class Byte
		var n = 9
	endclass

	function run( )
		var mine = Byte( )
		var theirs as std.Byte
		_ = theirs
		std.io.dumpln( " ", 4, 2.5, mine.n )
	endfunction
endnamespace

class Holder( of T )
	var held as T
endclass

class Fixed( of N as std.Int64 const )
	function size( ) as std.Int64
		return N
	endfunction
endclass

alias Small = std.Int8

function twice( x as std.Int64 ) as std.Int64
	return x * 2
endfunction

function Main( ) as std.Int32
	var a = std.Int64( 5 )
	var b = std.Int32( 6 )
	var c = 7 as std.UInt8
	var d as std.Boolean
	d = true
	std.io.dumpln( " ", a, b, c, d, std.Int32.Max, Small.Min )
	app.run( )
	var values = std.Int64[0]
	values.append( 1 )
	var h = Holder( of std.Float64 )( )
	_ = h
	std.io.dumpln( " ", "ok", values.size( ), Fixed( of 8 )( ).size( ) )
	_ = twice( a )
	return 0
endfunction

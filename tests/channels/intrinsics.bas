' Run by tests/channels.cmake, with probe.bas as std.probe.  Each value must be
' destroyed exactly once, whether it is kept inline or on the heap
import std.probe

class Owned
	private var h as Handle
	var id = 0

	function Owned( id as Int64 )
		self.id = id
	endfunction

	function ~Owned( )
		if id <> 0 then
			std.io.println( "destroy {}", id )
		endif
	endfunction
endclass

class Large
	var data as Int64[const 40]
	var name = ""

	function Large( )
	endfunction
endclass

class Aligned
	var x as std.simd.Int64x8

	function Aligned( )
	endfunction
endclass

class Empty
	function Empty( )
	endfunction
endclass

function make_large( n as Int64 ) as Large
	var result = Large( )
	for i = 0 to 40
		result.data[i] = n + i
	next
	result.name = std.format( "a long heap string, number {}", n )
	return result
endfunction

function make_aligned( n as Int64 ) as Aligned
	var result = Aligned( )
	result.x = std.simd.Int64x8( n )
	return result
endfunction

function Main( ) as Int32
	std.io.println( "int={}", std.probe.through( 1, 2, 3 ) )
	std.io.println( "bool={}", std.probe.through( true, false, false ) )
	std.io.println( "string={}", std.probe.through( std.format( "a long heap string {}", 1 ), std.format( "a long heap string {}", 2 ), std.format( "a long heap string {}", 3 ) ) )
	var words = { "x", "a long heap string in an array" } as String[]
	var got = std.probe.through( words, words, words )
	std.io.println( "array={},{}", got[0], got[1] )
	var large = std.probe.through( make_large( 100 ), make_large( 200 ), make_large( 300 ) )
	std.io.println( "large={},{},{}", large.data[0], large.data[39], large.name )
	var aligned = std.probe.through( make_aligned( 7 ), make_aligned( 8 ), make_aligned( 9 ) )
	std.io.println( "aligned={}", aligned.x[7] )
	_ = std.probe.through( Empty( ), Empty( ), Empty( ) )
	std.io.println( "empty done" )
	scope
		var owned = std.probe.through( Owned( 1 ), Owned( 2 ), Owned( 3 ) )
		std.io.println( "owned={}", owned.id )
	endscope
	var n = 5
	var g = function( ) n + 1
	var f = std.probe.through( g, g, g )
	std.io.println( "lambda={}", f( ) )
	return 0
endfunction

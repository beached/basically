' EXPECT: exit 0
' OUTPUT: 22 5
' OUTPUT: 7 7
' OUTPUT: 3
' OUTPUT: 2 104 45
' OUTPUT: 4 9
' OUTPUT: 44 3 2
' OUTPUT: 6 2 4
' A function gives a view of what its signature says, without copying

import std.char8_view

class Samples
	var values as Int64[]

	function Samples( )
		values = Int64[8]
		values[2] = 22
	endfunction

	function window( start as Int64 ) as MutableView( of Int64[] )
		return values.mutable_view( start, 4 )
	endfunction

	function peek( ) as View( of Int64[] )
		return values.view( )
	endfunction
endclass

function first_two( readonly a as Int64[] ) as View( of Int64[] )
	return a.view( 0, 2 )
endfunction

function all_of( a as Int64[] mutable ) as MutableView( of Int64[] )
	return a.mutable_view( )
endfunction

function tail( v as View( of Int64[] ) ) as View( of Int64[] )
	return v.view( 1 )
endfunction

function units( readonly s as String ) as std.Char8View
	var copy = s
	_ = copy.size( )
	return std.Char8View( s )
endfunction

function last( v as View( of Int64[] ) ) as View( of Int64[] )
	if v.size( ) > 1 then
		return last( v.view( 1 ) )
	endif
	return v
endfunction

function bytes_of( of T )( readonly v as T ) as View( of Byte[] )
	return std.as_bytes( v )
endfunction

function either( readonly a as Int64[], readonly b as Int64[], first as Boolean ) as View( of Int64[] ) from a, b
	if first then
		return a.view( )
	endif
	return b.view( )
endfunction

class Tiny
	var a as Int64[const 2]

	function all( ) as View( of Int64[] )
		return a.view( )
	endfunction

	function again( ) as View( of Int64[] )
		return all( )
	endfunction
endclass

customizable class AsBytes( of T )
	function bytes( readonly value as T ) as View( of Byte[] ) from value
endclass

customize AsBytes( of String )
	function bytes( readonly value as String ) as View( of Byte[] ) from value
		return std.as_bytes( value )
	endfunction
endcustomize

function count( of T )( readonly text as T ) as Int64
	var bytes = AsBytes( of T )( ).bytes( text )
	return bytes.size( )
endfunction

function compiled( ) as Int64
	var a = Int64[4]
	a[0] = 6
	return first_two( a )[0]
endfunction

const at_compile_time = compiled( )

function Main( _ as String[] ) as Int32
	var s = Samples( )
	scope
		var w = s.window( 2 )
		w[1] = 5
		std.io.dumpln( " ", w[0], w[1] )
	endscope

	var a = Int64[4]
	a[1] = 7
	scope
		var v = tail( first_two( a ) )
		std.io.dumpln( " ", v[0], a[1] )
	endscope
	scope
		var m = all_of( a )
		m[0] = 3
	endscope
	std.io.println( a[0] )

	var short = "hi"
	var long = "a long enough string to live on the heap, yes"
	var u = units( short )
	std.io.dumpln( " ", u.size( ), u[0] as UInt8, units( long ).size( ) )

	var t = Tiny( )
	t.a[1] = 9
	var all = t.again( )
	std.io.dumpln( " ", s.peek( ).size( ) / 2, all[1] )

	var word = "gen"
	var five = Int64[5]
	five[4] = 44
	std.io.dumpln( " ", last( five.view( ) )[0], bytes_of( word ).size( ), either( a, five, true ).size( ) - 2 )
	std.io.dumpln( " ", at_compile_time, count( short ), either( a, five, false ).size( ) - 1 )
	return 0
endfunction

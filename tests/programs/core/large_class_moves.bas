' EXPECT: exit 0
' OUTPUT: 7
' OUTPUT: 6
' OUTPUT: 5
' OUTPUT: 1 4 4 4 4 4
' OUTPUT: 2 2 5 4 5
' OUTPUT: 12 39 39
' Every way of moving a class with a large array in it.  The compiler copies its
' bytes, as loading it whole as one value is very slow to compile
import std.hash_map
import std.tuple

class Big
	var data as UInt32[const 4160]
	var n = 0
endclass

class Holder
	var big = Big( )
endclass

class Bad
	var big = Big( )
endclass

function make( n as Int64 ) as Big
	var b = Big( )
	b.n = n
	b.data[0] = n as UInt32
	b.data[4159] = n as UInt32
	return b
endfunction

function by_value( b as Big ) as Int64
	return b.n
endfunction

function swap_them( a as Big mutable, b as Big mutable )
	std.swap( a, b )
endfunction

function thrower( )
	var b = Bad( )
	b.big.n = 7
	throw b
endfunction

function apply( f, b as Big ) as Int64
	return f( b )
endfunction

function moves( )
	var h = Holder( )
	h.big = make( 1 )

	var a = make( 2 )
	var b = make( 3 )
	a = b
	b = make( 4 )
	swap_them( a, b )

	var items as Big[]
	items.append( make( 5 ) )
	items.append( a )
	items.insert( 0, b )
	items[0] = make( 6 )
	var taken = items.pop( )

	var maybe as std.Optional( of Big )
	maybe = std.Optional( of Big )( make( 8 ) )
	var other = maybe
	_ = other
	var boxes as Holder[]
	boxes.append( h )
	var t = std.Tuple( of Big, Int64 )( a, 1 )
	_ = t

	var f = function( )
		return a.n
	endfunction

	try
		thrower( )
	catch( e as Bad )
		std.io.println( "{}", e.big.n )
	endtry

	foreach x in items
		std.io.println( "{}", x.n )
	next

	std.io.println( "{} {} {} {} {} {}", h.big.n, by_value( a ), taken.n, f( ), a.data[0], b.data[4159] + 1u32 )
endfunction

function holders( )
	var f = function( b as Big )
		return b.n
	endfunction
	var a = make( 2 )
	var map as std.HashMap( of Int64, Big )
	map[1] = a
	_ = map.insert( 2, make( 3 ) )

	var pair = std.Tuple( of Big, Int64 )( make( 4 ), 1 )
	var copy = pair

	var grid as Big[const 3]
	grid[1] = make( 5 )
	var other = grid
	grid = other

	var held = make( 6 )
	var g = function( )
		return held.n + held.data[4159] as Int64
	endfunction

	var items as Big[]
	for i = 0 to 40
		items.append( make( i ) )
	next
	items.remove( 0 )
	items.reverse( )

	std.io.println( "{} {} {} {} {}", apply( f, a ), f( a ), map[1].n + map[2].n, copy[0].data[4159], grid[1].data[4159] )
	std.io.println( "{} {} {}", g( ), items[0].data[4159], items.size( ) )
endfunction

function Main( )
	moves( )
	holders( )
endfunction

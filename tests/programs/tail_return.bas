' EXPECT: exit 0
' OUTPUT: 125000250000
' OUTPUT: 500000
' OUTPUT: 10 20
' OUTPUT: 42

class Pair
	var a as Int64
	var b as Int64

	function Pair( x as Int64, y as Int64 )
		a = x
		b = y
	endfunction
endclass

noinline function sum_tail( n as Int64, acc as Int64 ) as Int64
	if n <= 0 then
		return acc
	endif
	tail_return sum_tail( n - 1, acc + n )
endfunction

noinline function set_void_inner( v as Int64, out as Int64 mutable )
	out = v
endfunction

function set_void_outer( v as Int64, out as Int64 mutable )
	tail_return set_void_inner( v, out )
endfunction

noinline function make_pair_inner( x as Int64, y as Int64 ) as Pair
	return Pair( x, y )
endfunction

function make_pair_outer( x as Int64, y as Int64 ) as Pair
	tail_return make_pair_inner( x, y )
endfunction

class Box
	var v as Int64

	function Box( x as Int64 )
		v = x
	endfunction

	noinline function inner( ) as Int64
		return v
	endfunction

	function outer( ) as Int64
		tail_return inner( )
	endfunction
endclass

function Main( ) as Int32
	' 500,000 deep recursion: would overflow stack at -O0 without musttail
	std.io.println( "{}", sum_tail( 500000, 0 ) )
	var total = 0
	set_void_outer( 500000, total )
	std.io.println( "{}", total )
	var p = make_pair_outer( 10, 20 )
	std.io.println( "{} {}", p.a, p.b )
	var b = Box( 42 )
	std.io.println( "{}", b.outer( ) )
	return 0
endfunction

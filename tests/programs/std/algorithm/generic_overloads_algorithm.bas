' EXPECT: exit 0
' The std.algorithm overloads that take a whole container, and those that take
' a comparison
import std.algorithm

alias algo = std.algorithm

function Same( a as Int64[], b as Int64[] ) as Boolean
	return algo.equal( a, b )
endfunction

function Main( ) as Int32
	readonly var eq = function( a as Int64, b as Int64 ) ( a = b )
	readonly var less = function( a as Int64, b as Int64 ) ( a < b )
	readonly var more = function( a as Int64, b as Int64 ) ( a > b )
	readonly var add = function( a as Int64, b as Int64 ) a + b
	readonly var odd = function( a as Int64 ) ( a % 2 = 1 )
	readonly var sorted = { 1, 2, 2, 3, 5 } as Int64[]

	if algo.search( sorted, { 2, 3 } as Int64[], eq ).value( ) <> 2 or not algo.equal( sorted, sorted, eq ) then
		return 1
	endif
	if algo.mismatch( sorted, { 1, 3 } as Int64[], eq ).value( ) <> 1 then
		return 2
	endif
	if not algo.lexicographical_compare( sorted, { 2 } as Int64[], less ) or not algo.is_sorted( sorted, less ) then
		return 3
	endif
	if algo.lower_bound( sorted, 2, less ) <> 1 or algo.upper_bound( sorted, 2, less ) <> 3 then
		return 4
	endif
	readonly var range = algo.equal_range( sorted, 2, less )
	if range.first <> 1 or range.second <> 3 or not algo.binary_search( sorted, 3, less ) then
		return 5
	endif

	var v = { 0, 0, 0 } as Int64[]
	algo.fill( v, 7 )
	if not Same( v, { 7, 7, 7 } as Int64[] ) then
		return 10
	endif
	var next_value = 0
	algo.generate( v, function( )
		next_value += 1
		return next_value
	endfunction )
	if not Same( v, { 1, 2, 3 } as Int64[] ) then
		return 11
	endif
	algo.transform( v, function( a as Int64 ) a * 10 )
	if not Same( v, { 10, 20, 30 } as Int64[] ) then
		return 12
	endif
	var out = { 0, 0, 0 } as Int64[]
	if algo.transform( v, out, function( a as Int64 ) a + 1 ) <> 3 or not Same( out, { 11, 21, 31 } as Int64[] ) then
		return 13
	endif
	if algo.copy( v, out ) <> 3 or not Same( out, v ) then
		return 14
	endif
	var other = { 4, 5, 6 } as Int64[]
	algo.swap_ranges( out.mutable_view( ), other )
	if not Same( out, { 4, 5, 6 } as Int64[] ) or not Same( other, v ) then
		return 15
	endif
	algo.swap_ranges( out, other.mutable_view( ) )
	if not Same( other, { 4, 5, 6 } as Int64[] ) or not Same( out, v ) then
		return 16
	endif
	algo.replace_if( other, odd, 0 )
	if not Same( other, { 4, 0, 6 } as Int64[] ) then
		return 17
	endif
	var r = { 1, 2, 3, 4 } as Int64[]
	if algo.remove_if( r, odd ) <> 2 or r[0] <> 2 or r[1] <> 4 then
		return 18
	endif
	var u = { 1, 1, 2, 2 } as Int64[]
	if algo.unique( u, eq ) <> 2 or u[1] <> 2 then
		return 19
	endif

	var s = { 3, 1, 2 } as Int64[]
	algo.unstable_sort( s )
	if not Same( s, { 1, 2, 3 } as Int64[] ) then
		return 20
	endif
	algo.unstable_sort( s, more )
	if not Same( s, { 3, 2, 1 } as Int64[] ) then
		return 21
	endif
	algo.sort( s, less )
	if not Same( s, { 1, 2, 3 } as Int64[] ) then
		return 22
	endif
	var n = { 5, 4, 3, 2, 1 } as Int64[]
	algo.nth_element( n, 2, less )
	if n[2] <> 3 then
		return 23
	endif
	algo.partial_sort( n, 2, less )
	if n[0] <> 1 or n[1] <> 2 then
		return 24
	endif
	var h = { 2, 5, 1, 4 } as Int64[]
	algo.make_heap( h, less )
	if h[0] <> 5 then
		return 25
	endif
	h.append( 9 )
	algo.push_heap( h, less )
	if h[0] <> 9 then
		return 26
	endif
	algo.pop_heap( h, less )
	if h[4] <> 9 or h[0] <> 5 then
		return 27
	endif
	_ = h.pop( )
	algo.sort_heap( h, less )
	if not Same( h, { 1, 2, 4, 5 } as Int64[] ) then
		return 28
	endif

	readonly var a = { 1, 3, 5 } as Int64[]
	readonly var b = { 3, 4 } as Int64[]
	var m = { 0, 0, 0, 0, 0 } as Int64[]
	if algo.merge( a, b, m, less ) <> 5 or not Same( m, { 1, 3, 3, 4, 5 } as Int64[] ) then
		return 30
	endif
	var p = { 1, 4, 2, 3 } as Int64[]
	algo.inplace_merge( p.mutable_view( ), 2 )
	if not Same( p, { 1, 2, 3, 4 } as Int64[] ) then
		return 31
	endif
	p = { 1, 4, 2, 3 } as Int64[]
	algo.inplace_merge( p, 2 )
	if not Same( p, { 1, 2, 3, 4 } as Int64[] ) then
		return 32
	endif
	p = { 4, 1, 3, 2 } as Int64[]
	algo.inplace_merge( p, 2, more )
	if not Same( p, { 4, 3, 2, 1 } as Int64[] ) then
		return 33
	endif
	var d = { 0, 0, 0, 0, 0 } as Int64[]
	if algo.set_union( a, b, d, less ) <> 4 or d[2] <> 4 then
		return 34
	endif
	if algo.set_intersection( a, b, d, less ) <> 1 or d[0] <> 3 then
		return 35
	endif
	d[0] = 0
	if algo.set_intersection( a, b, d ) <> 1 or d[0] <> 3 then
		return 36
	endif
	if algo.set_difference( a, b, d, less ) <> 2 or d[1] <> 5 then
		return 37
	endif
	if algo.set_symmetric_difference( a, b, d, less ) <> 3 or d[1] <> 4 then
		return 38
	endif
	d[1] = 0
	if algo.set_symmetric_difference( a, b, d ) <> 3 or d[1] <> 4 then
		return 39
	endif

	var scan = { 1, 2, 3 } as Int64[]
	algo.inclusive_scan( scan )
	if not Same( scan, { 1, 3, 6 } as Int64[] ) then
		return 40
	endif
	readonly var src = { 1, 2, 3 } as Int64[]
	var res = { 0, 0, 0 } as Int64[]
	if algo.inclusive_scan( src, res.mutable_view( ), add ) <> 3 or not Same( res, { 1, 3, 6 } as Int64[] ) then
		return 41
	endif
	algo.fill( res, 0 )
	if algo.inclusive_scan( src, res, add ) <> 3 or not Same( res, { 1, 3, 6 } as Int64[] ) then
		return 42
	endif
	scan = { 1, 2, 3 } as Int64[]
	algo.exclusive_scan( scan.mutable_view( ), 10 )
	if not Same( scan, { 10, 11, 13 } as Int64[] ) then
		return 43
	endif
	scan = { 1, 2, 3 } as Int64[]
	algo.exclusive_scan( scan, 10 )
	if not Same( scan, { 10, 11, 13 } as Int64[] ) then
		return 44
	endif
	if algo.exclusive_scan( src, res, 10 ) <> 3 or not Same( res, { 10, 11, 13 } as Int64[] ) then
		return 45
	endif
	algo.fill( res, 0 )
	if algo.exclusive_scan( src, res.mutable_view( ), 10, add ) <> 3 or not Same( res, { 10, 11, 13 } as Int64[] ) then
		return 46
	endif
	algo.fill( res, 0 )
	if algo.exclusive_scan( src, res, 10, add ) <> 3 or not Same( res, { 10, 11, 13 } as Int64[] ) then
		return 47
	endif
	var diff = { 1, 3, 6 } as Int64[]
	algo.adjacent_difference( diff )
	if not Same( diff, src ) then
		return 48
	endif
	readonly var sub = function( a as Int64, b as Int64 ) a - b
	if algo.adjacent_difference( { 1, 3, 6 } as Int64[], res.mutable_view( ), sub ) <> 3 or not Same( res, src ) then
		return 49
	endif
	algo.fill( res, 0 )
	if algo.adjacent_difference( { 1, 3, 6 } as Int64[], res, sub ) <> 3 or not Same( res, src ) then
		return 50
	endif
	var perm = { 1, 2, 3 } as Int64[]
	if not algo.next_permutation( perm, less ) or not Same( perm, { 1, 3, 2 } as Int64[] ) then
		return 51
	endif
	if not algo.prev_permutation( perm, less ) or not Same( perm, src ) then
		return 52
	endif
	return 0
endfunction

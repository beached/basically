' EXPECT: exit 0
' Tier 1 std.algorithm tests across arrays, fixed arrays, View, MutableView,
' multidimensional row views, move-only types, and custom-swap types.
import std.algorithm

alias algo = std.algorithm

class KeyVal
	var key = 0 as Int64
	var order = 0 as Int64

	function KeyVal( )
	endfunction

	function KeyVal( k as Int64, o as Int64 )
		key = k
		order = o
	endfunction
endclass

class MoveItem
	var key = 0 as Int64
	private var tag as Handle

	function MoveItem( )
	endfunction

	function MoveItem( k as Int64 )
		key = k
	endfunction
endclass

class TrackedSwap
	var key = 0 as Int64
	var swaps = 0 as Int64

	function TrackedSwap( )
	endfunction

	function TrackedSwap( k as Int64 )
		key = k
	endfunction

	function swap( other as TrackedSwap mutable )
		std.swap( key, other.key )
		swaps = swaps + 1
		other.swaps = other.swaps + 1
	endfunction
endclass

function Main( ) as Int32
	' ------------------------------------------------------------------------
	' Predicates, counting, searching
	' ------------------------------------------------------------------------
	var a = { 2, 4, 6, 8, 6 } as Int64[]
	var empty as Int64[]

	if not algo.all_of( a, function( x as Int64 ) ( x % 2 = 0 ) ) then
		return 1
	endif
	if not algo.all_of( empty, function( x as Int64 ) x > 0 ) then
		return 2
	endif
	if not algo.any_of( a, function( x as Int64 ) ( x = 8 ) ) or algo.any_of( empty, function( _ as Int64 ) true ) then
		return 3
	endif
	if not algo.none_of( a, function( x as Int64 ) x % 2 <> 0 ) then
		return 4
	endif
	if algo.count( a, 6 ) <> 2 or algo.count( a.view( 1, 3 ), 6 ) <> 1 then
		return 5
	endif
	if algo.count_if( a, function( x as Int64 ) x >= 6 ) <> 3 then
		return 6
	endif

	if algo.find( a.view( ), 6 ).value( ) <> 2 or algo.find( a.view( ), 6, 3 ).value( ) <> 4 then
		return 7
	endif
	if algo.find( a.view( ), 99 ).has_value( ) then
		return 8
	endif
	if algo.find_if( a.view( ), function( x as Int64 ) x > 5 ).value( ) <> 2 then
		return 9
	endif
	if algo.find_if_not( a.view( ), function( x as Int64 ) x < 5 ).value( ) <> 2 then
		return 10
	endif
	if not algo.contains( a.view( ), 8 ) or algo.contains( a.view( ), 7 ) then
		return 11
	endif
	if not algo.contains_if( a.view( ), function( x as Int64 ) ( x = 4 ) ) then
		return 12
	endif

	var dup = { 1, 2, 2, 3, 4 } as Int64[]
	if algo.adjacent_find( dup ).value( ) <> 1 then
		return 13
	endif
	if algo.adjacent_find( a ).has_value( ) then
		return 14
	endif
	if algo.adjacent_find( a, function( x as Int64, y as Int64 ) ( y = x + 2 ) ).value( ) <> 0 then
		return 15
	endif

	var hay = { 1, 2, 3, 4, 5, 6 } as Int64[]
	var ndl = { 3, 4, 5 } as Int64[]
	if algo.search( hay.view( ), ndl.view( ) ).value( ) <> 2 then
		return 16
	endif
	if algo.search( hay, empty ).value( ) <> 0 then
		return 17
	endif
	if algo.search( hay, { 4, 6 } as Int64[] ).has_value( ) then
		return 18
	endif
	if not algo.starts_with( hay.view( ), { 1, 2, 3 } as Int64[] ) or algo.starts_with( hay, { 2, 3 } as Int64[] ) then
		return 19
	endif
	if not algo.ends_with( hay.view( ), { 5, 6 } as Int64[] ) or algo.ends_with( hay, { 4, 5 } as Int64[] ) then
		return 20
	endif

	' ------------------------------------------------------------------------
	' Comparisons and extrema
	' ------------------------------------------------------------------------
	if not algo.equal( hay.view( 2, 3 ), ndl ) or algo.equal( hay, ndl ) then
		return 21
	endif
	if algo.mismatch( hay, { 1, 2, 9, 4 } as Int64[] ).value( ) <> 2 then
		return 22
	endif
	if algo.mismatch( hay.view( 0, 3 ), { 1, 2, 3 } as Int64[] ).has_value( ) then
		return 23
	endif
	if algo.mismatch( { 1, 2 } as Int64[], { 1, 2, 3 } as Int64[] ).value( ) <> 2 then
		return 24
	endif
	if not algo.lexicographical_compare( { 1, 2 } as Int64[], { 1, 2, 0 } as Int64[] ) then
		return 25
	endif
	if algo.lexicographical_compare( { 1, 3 } as Int64[], { 1, 2, 9 } as Int64[] ) then
		return 26
	endif

	var vals = { 5, 1, 9, 1, 9, 3 } as Int64[]
	if algo.min_element( vals ).value( ) <> 1 or algo.max_element( vals ).value( ) <> 2 then
		return 27
	endif
	var mm = algo.minmax_element( vals ).value( )
	if mm.first <> 1 or mm.second <> 4 then
		return 28
	endif
	if algo.min_element( empty ).has_value( ) or algo.minmax_element( empty ).has_value( ) then
		return 29
	endif

	' ------------------------------------------------------------------------
	' Sorted-range and binary search
	' ------------------------------------------------------------------------
	var sorted = { 1, 2, 2, 2, 5, 8 } as Int64[]
	if not algo.is_sorted( sorted ) or algo.is_sorted( vals ) then
		return 30
	endif
	if algo.is_sorted_until( vals ) <> 1 then
		return 31
	endif
	if algo.lower_bound( sorted.view( ), 2 ) <> 1 or algo.upper_bound( sorted.view( ), 2 ) <> 4 then
		return 32
	endif
	var er = algo.equal_range( sorted, 2 )
	if er.first <> 1 or er.second <> 4 then
		return 33
	endif
	if not algo.binary_search( sorted, 5 ) or algo.binary_search( sorted, 4 ) then
		return 34
	endif

	' ------------------------------------------------------------------------
	' In-place mutations: fill, iota, generate, transform, copy, copy_if, replace
	' ------------------------------------------------------------------------
	var buf = Int64[6]
	algo.fill( buf.mutable_view( 1, 4 ), 7 )
	if not algo.equal( buf, { 0, 7, 7, 7, 7, 0 } as Int64[] ) then
		return 35
	endif

	algo.iota( buf, 10 )
	if not algo.equal( buf, { 10, 11, 12, 13, 14, 15 } as Int64[] ) then
		return 36
	endif

	var next_v = 1 as Int64
	algo.generate( buf.mutable_view( 0, 3 ), function( ) as Int64
		var out = next_v
		next_v = next_v * 2
		return out
	endfunction )
	if not algo.equal( buf, { 1, 2, 4, 13, 14, 15 } as Int64[] ) then
		return 37
	endif

	algo.transform( buf.mutable_view( 0, 3 ), function( x as Int64 ) x * 10 )
	if not algo.equal( buf, { 10, 20, 40, 13, 14, 15 } as Int64[] ) then
		return 38
	endif

	var dst = Int64[6]
	var copied = algo.transform( buf.view( 0, 3 ), dst.mutable_view( ), function( x as Int64 ) x + 1 )
	if copied <> 3 or not algo.equal( dst.view( 0, 3 ), { 11, 21, 41 } as Int64[] ) then
		return 39
	endif

	var c1 = algo.copy( { 9, 8, 7 } as Int64[], dst.mutable_view( 3, 3 ) )
	if c1 <> 3 or not algo.equal( dst, { 11, 21, 41, 9, 8, 7 } as Int64[] ) then
		return 40
	endif

	var evens = Int64[6]
	var ec = algo.copy_if( { 1, 2, 3, 4, 5, 6 } as Int64[], evens, function( x as Int64 ) ( x % 2 = 0 ) )
	if ec <> 3 or not algo.equal( evens.view( 0, 3 ), { 2, 4, 6 } as Int64[] ) then
		return 41
	endif

	algo.replace( dst, 21, 210 )
	algo.replace_if( dst.mutable_view( 3, 3 ), function( x as Int64 ) x < 9, 0 )
	if not algo.equal( dst, { 11, 210, 41, 9, 0, 0 } as Int64[] ) then
		return 42
	endif

	' swap_ranges across views and containers
	var left = { 1, 2, 3, 4 } as Int64[]
	var right = { 10, 20, 30, 40 } as Int64[]
	algo.swap_ranges( left.mutable_view( 1, 2 ), right.mutable_view( 1, 2 ) )
	if not algo.equal( left, { 1, 20, 30, 4 } as Int64[] ) or not algo.equal( right, { 10, 2, 3, 40 } as Int64[] ) then
		return 43
	endif
	algo.swap_ranges( left, right )
	if not algo.equal( left, { 10, 2, 3, 40 } as Int64[] ) then
		return 44
	endif

	' ------------------------------------------------------------------------
	' reverse, rotate_left, rotate_right
	' ------------------------------------------------------------------------
	var seq = { 1, 2, 3, 4, 5 } as Int64[]
	algo.reverse( seq.mutable_view( 1, 3 ) )
	if not algo.equal( seq, { 1, 4, 3, 2, 5 } as Int64[] ) then
		return 45
	endif
	algo.reverse( seq )
	if not algo.equal( seq, { 5, 2, 3, 4, 1 } as Int64[] ) then
		return 46
	endif

	var rot = { 1, 2, 3, 4, 5 } as Int64[]
	algo.rotate_left( rot, 2 )
	if not algo.equal( rot, { 3, 4, 5, 1, 2 } as Int64[] ) then
		return 47
	endif
	algo.rotate_right( rot, 7 )
	if not algo.equal( rot, { 1, 2, 3, 4, 5 } as Int64[] ) then
		return 48
	endif

	' ------------------------------------------------------------------------
	' partition, is_partitioned, partition_point, remove, remove_if, unique
	' ------------------------------------------------------------------------
	var part = { 1, 2, 3, 4, 5, 6 } as Int64[]
	var split = algo.partition( part, function( x as Int64 ) ( x % 2 = 0 ) )
	if split <> 3 or not algo.is_partitioned( part, function( x as Int64 ) ( x % 2 = 0 ) ) then
		return 49
	endif
	if algo.partition_point( part.view( ), function( x as Int64 ) ( x % 2 = 0 ) ) <> 3 then
		return 50
	endif

	var rem1 = { 1, 2, 3, 2, 4, 2, 5 } as Int64[]
	var rem_n = algo.remove( rem1, 2 )
	if rem_n <> 4 or not algo.equal( rem1.view( 0, rem_n ), { 1, 3, 4, 5 } as Int64[] ) then
		return 51
	endif

	var rem2 = { 1, 2, 3, 4, 5, 6 } as Int64[]
	var rem2_n = algo.remove_if( rem2.mutable_view( ), function( x as Int64 ) x % 2 <> 0 )
	if rem2_n <> 3 or not algo.equal( rem2.view( 0, rem2_n ), { 2, 4, 6 } as Int64[] ) then
		return 52
	endif

	var uniq = { 1, 1, 2, 2, 2, 3, 1, 1 } as Int64[]
	var uniq_n = algo.unique( uniq )
	if uniq_n <> 4 or not algo.equal( uniq.view( 0, uniq_n ), { 1, 2, 3, 1 } as Int64[] ) then
		return 53
	endif

	' ------------------------------------------------------------------------
	' sort and unstable_sort: subrange, stability, 2-D row, move-only, custom swap
	' ------------------------------------------------------------------------
	var sub = { 99, 5, 1, 4, 2, 3, -99 } as Int64[]
	algo.sort( sub.mutable_view( 1, 5 ) )
	if not algo.equal( sub, { 99, 1, 2, 3, 4, 5, -99 } as Int64[] ) then
		return 54
	endif

	var kvs = { KeyVal( 2, 0 ), KeyVal( 1, 1 ), KeyVal( 2, 2 ), KeyVal( 1, 3 ) } as KeyVal[]
	algo.sort( kvs.mutable_view( ), function( x as KeyVal, y as KeyVal ) x.key < y.key )
	if kvs[0].order <> 1 or kvs[1].order <> 3 or kvs[2].order <> 0 or kvs[3].order <> 2 then
		return 55
	endif

	var grid = { { 3, 1, 2 }, { 9, 7, 8 } } as Int64[,]
	algo.sort( grid.mutable_view( 0 ) )
	algo.unstable_sort( grid.mutable_view( 1 ), function( x as Int64, y as Int64 ) x > y )
	if grid[0, 0] <> 1 or grid[0, 1] <> 2 or grid[0, 2] <> 3 or grid[1, 0] <> 9 or grid[1, 1] <> 8 or grid[1, 2] <> 7 then
		return 56
	endif

	var mos as MoveItem[]
	mos.append( MoveItem( 30 ) )
	mos.append( MoveItem( 10 ) )
	mos.append( MoveItem( 20 ) )
	algo.unstable_sort( mos.mutable_view( ), function( x as MoveItem, y as MoveItem ) x.key < y.key )
	if mos[0].key <> 10 or mos[1].key <> 20 or mos[2].key <> 30 then
		return 57
	endif

	var ts = { TrackedSwap( 3 ), TrackedSwap( 1 ), TrackedSwap( 2 ) } as TrackedSwap[]
	algo.reverse( ts.mutable_view( ) )
	if ts[0].key <> 2 or ts[1].key <> 1 or ts[2].key <> 3 or ts[0].swaps <> 1 or ts[2].swaps <> 1 then
		return 58
	endif

	' Fixed array container overload
	var fixed = { 4, 2, 3, 1 } as Int64[const 4]
	algo.sort( fixed )
	if fixed[0] <> 1 or fixed[1] <> 2 or fixed[2] <> 3 or fixed[3] <> 4 then
		return 59
	endif

	return 0
endfunction

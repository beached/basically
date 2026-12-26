' EXPECT: exit 0
' Tier 2 std.algorithm tests: selection, partial_sort, heaps, sorted merges/sets,
' and numeric folds/scans across arrays, Views, MutableViews, and move-only types.
import std.algorithm

alias algo = std.algorithm

class TagItem
	var key = 0 as Int64
	var tag = 0 as Int64

	function TagItem( )
	endfunction

	function TagItem( k as Int64, t as Int64 )
		key = k
		tag = t
	endfunction
endclass

class MoveVal
	var key = 0 as Int64
	private var h as Handle

	function MoveVal( )
	endfunction

	function MoveVal( k as Int64 )
		key = k
	endfunction
endclass

function Main( ) as Int32
	' ------------------------------------------------------------------------
	' nth_element and partial_sort
	' ------------------------------------------------------------------------
	var nums = { 9, 1, 8, 2, 7, 3, 6, 4, 5, 0, 12, 11, 10, 15, 14, 13, 19, 18, 17, 16 } as Int64[]
	algo.nth_element( nums, 7 )
	if nums[7] <> 7 then
		return 1
	endif
	for i = 0 to 7
		if nums[i] > nums[7] then
			return 2
		endif
	next
	for i = 8 to nums.size( )
		if nums[i] < nums[7] then
			return 3
		endif
	next

	' nth_element on subrange MutableView
	var sub = { 100, 5, 2, 4, 1, 3, -100 } as Int64[]
	algo.nth_element( sub.mutable_view( 1, 5 ), 2 )
	if sub[0] <> 100 or sub[6] <> -100 or sub[3] <> 3 then
		return 4
	endif

	' partial_sort on container and subrange MutableView
	var ps = { 9, 4, 7, 1, 8, 2, 6, 3, 5 } as Int64[]
	algo.partial_sort( ps, 4 )
	if not algo.equal( ps.view( 0, 4 ), { 1, 2, 3, 4 } as Int64[] ) then
		return 5
	endif
	algo.partial_sort( ps.mutable_view( 4, 5 ), 2, function( a as Int64, b as Int64 ) a > b )
	if ps[4] <> 9 or ps[5] <> 8 then
		return 6
	endif

	' Move-only partial_sort & nth_element via MutableView
	var mos as MoveVal[]
	mos.append( MoveVal( 50 ) )
	mos.append( MoveVal( 10 ) )
	mos.append( MoveVal( 40 ) )
	mos.append( MoveVal( 20 ) )
	mos.append( MoveVal( 30 ) )
	algo.partial_sort( mos.mutable_view( ), 3, function( a as MoveVal, b as MoveVal ) a.key < b.key )
	if mos[0].key <> 10 or mos[1].key <> 20 or mos[2].key <> 30 then
		return 7
	endif

	' ------------------------------------------------------------------------
	' Heap operations
	' ------------------------------------------------------------------------
	var h = { 3, 1, 4, 1, 5, 9, 2, 6 } as Int64[]
	if algo.is_heap( h ) then
		return 8
	endif
	if algo.is_heap_until( h ) <> 2 then
		return 9
	endif
	algo.make_heap( h )
	if not algo.is_heap( h ) or h[0] <> 9 then
		return 10
	endif
	h.append( 10 )
	algo.push_heap( h )
	if not algo.is_heap( h ) or h[0] <> 10 then
		return 11
	endif
	algo.pop_heap( h )
	if h[h.size( ) - 1] <> 10 or not algo.is_heap( h.view( 0, h.size( ) - 1 ) ) then
		return 12
	endif
	var top = h.pop( )
	if top <> 10 then
		return 13
	endif
	algo.sort_heap( h )
	if not algo.equal( h, { 1, 1, 2, 3, 4, 5, 6, 9 } as Int64[] ) then
		return 14
	endif

	' Min-heap using custom comparator on MutableView
	var mh = { 5, 3, 8, 1, 4 } as Int64[]
	algo.make_heap( mh.mutable_view( ), function( a as Int64, b as Int64 ) a > b )
	if mh[0] <> 1 or not algo.is_heap( mh.view( ), function( a as Int64, b as Int64 ) a > b ) then
		return 15
	endif

	' ------------------------------------------------------------------------
	' includes, merge, inplace_merge, set_* operations
	' ------------------------------------------------------------------------
	var s1 = { 1, 2, 2, 3, 5, 7 } as Int64[]
	var s2 = { 2, 2, 5 } as Int64[]
	var s3 = { 2, 2, 2 } as Int64[]
	if not algo.includes( s1, s2 ) or algo.includes( s1, s3 ) then
		return 16
	endif

	var m_out = Int64[9]
	var m_n = algo.merge( s1.view( ), s2.view( ), m_out )
	if m_n <> 9 or not algo.equal( m_out, { 1, 2, 2, 2, 2, 3, 5, 5, 7 } as Int64[] ) then
		return 17
	endif

	' inplace_merge stability check
	var im = { TagItem( 1, 0 ), TagItem( 2, 1 ), TagItem( 4, 2 ), TagItem( 2, 3 ), TagItem( 3, 4 ), TagItem( 4, 5 ) } as TagItem[]
	algo.inplace_merge( im.mutable_view( ), 3, function( a as TagItem, b as TagItem ) a.key < b.key )
	if im[0].tag <> 0 or im[1].tag <> 1 or im[2].tag <> 3 or im[3].tag <> 4 or im[4].tag <> 2 or im[5].tag <> 5 then
		return 18
	endif

	var set_a = { 1, 2, 2, 3, 5 } as Int64[]
	var set_b = { 2, 3, 4, 5, 6 } as Int64[]
	var set_out = Int64[10]

	var u_n = algo.set_union( set_a, set_b, set_out )
	if u_n <> 7 or not algo.equal( set_out.view( 0, u_n ), { 1, 2, 2, 3, 4, 5, 6 } as Int64[] ) then
		return 19
	endif

	var i_n = algo.set_intersection( set_a, set_b, set_out.mutable_view( ) )
	if i_n <> 3 or not algo.equal( set_out.view( 0, i_n ), { 2, 3, 5 } as Int64[] ) then
		return 20
	endif

	var d_n = algo.set_difference( set_a, set_b, set_out )
	if d_n <> 2 or not algo.equal( set_out.view( 0, d_n ), { 1, 2 } as Int64[] ) then
		return 21
	endif

	var sd_n = algo.set_symmetric_difference( set_a, set_b, set_out.mutable_view( ) )
	if sd_n <> 4 or not algo.equal( set_out.view( 0, sd_n ), { 1, 2, 4, 6 } as Int64[] ) then
		return 22
	endif

	' ------------------------------------------------------------------------
	' Numeric reductions and scans
	' ------------------------------------------------------------------------
	var xs = { 1, 2, 3, 4, 5 } as Int64[]
	var empty as Int64[]
	if algo.sum( xs ) <> 15 or algo.sum( xs.view( 1, 3 ), 100 ) <> 109 or algo.sum( empty ) <> 0 then
		return 23
	endif
	if algo.product( xs ) <> 120 or algo.product( xs.view( 0, 3 ), 10 ) <> 60 or algo.product( empty ) <> 1 then
		return 24
	endif
	if algo.fold( xs, 0 as Int64, function( acc as Int64, v as Int64 ) acc * 10 + v ) <> 12345 then
		return 25
	endif
	if algo.inner_product( { 1, 2, 3 } as Int64[], { 4, 5, 6 } as Int64[], 0 as Int64 ) <> 32 then
		return 26
	endif
	if algo.inner_product( { 1, 2, 3 } as Int64[], { 1, 2, 4 } as Int64[], 0 as Int64, function( a as Int64, b as Int64 ) a + b, function( a as Int64, b as Int64 ) std.simd.select( a = b, 1 as Int64, 0 as Int64 ) ) <> 2 then
		return 27
	endif

	' inclusive_scan (out-of-place and in-place, default and custom op)
	var scan_out = Int64[5]
	var sc_n = algo.inclusive_scan( xs, scan_out )
	if sc_n <> 5 or not algo.equal( scan_out, { 1, 3, 6, 10, 15 } as Int64[] ) then
		return 28
	endif
	var ip_inc = { 1, 2, 3, 4 } as Int64[]
	algo.inclusive_scan( ip_inc.mutable_view( ) )
	if not algo.equal( ip_inc, { 1, 3, 6, 10 } as Int64[] ) then
		return 29
	endif
	var ip_mul = { 2, 3, 4 } as Int64[]
	algo.inclusive_scan( ip_mul, function( a as Int64, b as Int64 ) a * b )
	if not algo.equal( ip_mul, { 2, 6, 24 } as Int64[] ) then
		return 30
	endif

	' exclusive_scan (out-of-place and in-place, default and custom op)
	var ex_out = Int64[5]
	var ex_n = algo.exclusive_scan( xs.view( ), ex_out.mutable_view( ), 0 as Int64 )
	if ex_n <> 5 or not algo.equal( ex_out, { 0, 1, 3, 6, 10 } as Int64[] ) then
		return 31
	endif
	var ip_ex = { 2, 3, 4 } as Int64[]
	algo.exclusive_scan( ip_ex, 1 as Int64, function( a as Int64, b as Int64 ) a * b )
	if not algo.equal( ip_ex, { 1, 2, 6 } as Int64[] ) then
		return 32
	endif

	' adjacent_difference (out-of-place and in-place, default and custom op)
	var ad_src = { 1, 3, 6, 10, 15 } as Int64[]
	var ad_out = Int64[5]
	var ad_n = algo.adjacent_difference( ad_src, ad_out )
	if ad_n <> 5 or not algo.equal( ad_out, { 1, 2, 3, 4, 5 } as Int64[] ) then
		return 33
	endif
	algo.adjacent_difference( ad_src.mutable_view( ) )
	if not algo.equal( ad_src, { 1, 2, 3, 4, 5 } as Int64[] ) then
		return 34
	endif
	var ad_sum = { 1, 2, 3, 4 } as Int64[]
	algo.adjacent_difference( ad_sum, function( cur as Int64, prev as Int64 ) cur + prev )
	if not algo.equal( ad_sum, { 1, 3, 5, 7 } as Int64[] ) then
		return 35
	endif

	return 0
endfunction

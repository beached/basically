' EXPECT: exit 0
' Tier 3 std.algorithm tests: next_permutation, prev_permutation, is_permutation,
' shift_left, shift_right, and stable_partition.
import std.algorithm

alias algo = std.algorithm

class MoveEntry
	var key = 0 as Int64
	private var h as Handle

	function MoveEntry( )
	endfunction

	function MoveEntry( k as Int64 )
		key = k
	endfunction
endclass

function Main( ) as Int32
	' ------------------------------------------------------------------------
	' next_permutation and prev_permutation
	' ------------------------------------------------------------------------
	var p = { 1, 2, 3 } as Int64[]
	var count = 1 as Int64
	while algo.next_permutation( p )
		count = count + 1
	wend
	' 3! = 6 permutations, wraps back to {1, 2, 3}
	if count <> 6 or not algo.equal( p, { 1, 2, 3 } as Int64[] ) then
		return 1
	endif

	' Duplicates: {1, 1, 2} has 3 distinct permutations
	var pd = { 1, 1, 2 } as Int64[]
	var dcount = 1 as Int64
	while algo.next_permutation( pd.mutable_view( ) )
		dcount = dcount + 1
	wend
	if dcount <> 3 or not algo.equal( pd, { 1, 1, 2 } as Int64[] ) then
		return 2
	endif

	' prev_permutation from {3, 2, 1}
	var pr = { 3, 2, 1 } as Int64[]
	var rcount = 1 as Int64
	while algo.prev_permutation( pr )
		rcount = rcount + 1
	wend
	if rcount <> 6 or not algo.equal( pr, { 3, 2, 1 } as Int64[] ) then
		return 3
	endif

	' Subrange next_permutation leaves outer elements untouched
	var sub = { 99, 1, 2, 3, -99 } as Int64[]
	if not algo.next_permutation( sub.mutable_view( 1, 3 ) ) then
		return 4
	endif
	if not algo.equal( sub, { 99, 1, 3, 2, -99 } as Int64[] ) then
		return 5
	endif

	' ------------------------------------------------------------------------
	' is_permutation
	' ------------------------------------------------------------------------
	if not algo.is_permutation( { 1, 2, 2, 3 } as Int64[], { 2, 3, 1, 2 } as Int64[] ) then
		return 6
	endif
	if algo.is_permutation( { 1, 2, 2, 3 } as Int64[], { 1, 2, 3, 3 } as Int64[] ) then
		return 7
	endif
	if algo.is_permutation( { 1, 2 } as Int64[], { 1, 2, 3 } as Int64[] ) then
		return 8
	endif
	var empty as Int64[]
	if not algo.is_permutation( empty.view( ), empty ) then
		return 9
	endif
	if not algo.is_permutation( { 1, 2, 3 } as Int64[], { 11, 12, 13 } as Int64[], function( x as Int64, y as Int64 ) ( x % 10 = y % 10 ) ) then
		return 10
	endif

	' ------------------------------------------------------------------------
	' shift_left and shift_right
	' ------------------------------------------------------------------------
	var sl = { 1, 2, 3, 4, 5 } as Int64[]
	var sl_n = algo.shift_left( sl, 2 )
	if sl_n <> 3 or not algo.equal( sl.view( 0, sl_n ), { 3, 4, 5 } as Int64[] ) then
		return 11
	endif
	if algo.shift_left( sl.mutable_view( ), 0 ) <> 5 or algo.shift_left( sl.mutable_view( ), 10 ) <> 0 then
		return 12
	endif

	var sr = { 1, 2, 3, 4, 5 } as Int64[]
	var sr_start = algo.shift_right( sr, 2 )
	if sr_start <> 2 or not algo.equal( sr.view( sr_start ), { 1, 2, 3 } as Int64[] ) then
		return 13
	endif
	if algo.shift_right( sr.mutable_view( ), 0 ) <> 0 or algo.shift_right( sr.mutable_view( ), 10 ) <> 5 then
		return 14
	endif

	' ------------------------------------------------------------------------
	' stable_partition (preserves relative order of both halves + move-only)
	' ------------------------------------------------------------------------
	var sp = { 1, 2, 3, 4, 5, 6, 7, 8 } as Int64[]
	var sp_mid = algo.stable_partition( sp, function( x as Int64 ) ( x % 2 = 0 ) )
	if sp_mid <> 4 or not algo.equal( sp, { 2, 4, 6, 8, 1, 3, 5, 7 } as Int64[] ) then
		return 15
	endif

	' Subrange stable_partition
	var sp_sub = { 99, 5, 2, 7, 4, 9, -99 } as Int64[]
	var sp_sub_mid = algo.stable_partition( sp_sub.mutable_view( 1, 5 ), function( x as Int64 ) ( x % 2 = 0 ) )
	if sp_sub_mid <> 2 or not algo.equal( sp_sub, { 99, 2, 4, 5, 7, 9, -99 } as Int64[] ) then
		return 16
	endif

	' Move-only stable_partition and shift_left through MutableView
	var mos as MoveEntry[]
	mos.append( MoveEntry( 1 ) )
	mos.append( MoveEntry( 2 ) )
	mos.append( MoveEntry( 3 ) )
	mos.append( MoveEntry( 4 ) )
	mos.append( MoveEntry( 5 ) )
	var m_mid = algo.stable_partition( mos.mutable_view( ), function( e as MoveEntry ) ( e.key % 2 = 0 ) )
	if m_mid <> 2 or mos[0].key <> 2 or mos[1].key <> 4 or mos[2].key <> 1 or mos[3].key <> 3 or mos[4].key <> 5 then
		return 17
	endif

	var m_sl = algo.shift_left( mos.mutable_view( ), 2 )
	if m_sl <> 3 or mos[0].key <> 1 or mos[1].key <> 3 or mos[2].key <> 5 then
		return 18
	endif

	return 0
endfunction

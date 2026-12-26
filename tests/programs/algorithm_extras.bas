' EXPECT: exit 0
' Tests for reverse searches (find_last, find_last_if, find_last_if_not, find_end)
' and minor helpers (find_first_of, clamp, copy_backward, fold_right).
import std.algorithm

alias algo = std.algorithm

function Main( ) as Int32
	' find_last, find_last_if, find_last_if_not
	var a = { 1, 2, 3, 2, 5, 2, 1 } as Int64[]
	var empty as Int64[]
	if algo.find_last( a, 2 ).value( ) <> 5 or algo.find_last( a.view( 0, 5 ), 2 ).value( ) <> 3 then
		return 1
	endif
	if algo.find_last( a, 99 ).has_value( ) or algo.find_last( empty, 1 ).has_value( ) then
		return 2
	endif
	if algo.find_last_if( a, function( x as Int64 ) x > 2 ).value( ) <> 4 then
		return 3
	endif
	if algo.find_last_if_not( a, function( x as Int64 ) x < 3 ).value( ) <> 4 then
		return 4
	endif

	' find_first_of (default and custom eq)
	var b = { 10, 20, 30, 40, 50 } as Int64[]
	if algo.find_first_of( b.view( ), { 40, 20 } as Int64[] ).value( ) <> 1 then
		return 5
	endif
	if algo.find_first_of( b.view( ), { 40, 20 } as Int64[], 2 ).value( ) <> 3 then
		return 6
	endif
	if algo.find_first_of( b, { 99, 88 } as Int64[] ).has_value( ) or algo.find_first_of( b, empty ).has_value( ) then
		return 7
	endif
	if algo.find_first_of( { 11, 22, 33 } as Int64[], { 2, 5 } as Int64[], function( x as Int64, y as Int64 ) ( x % 10 = y ) ).value( ) <> 1 then
		return 8
	endif

	' find_end (default and custom eq)
	var hay = { 1, 2, 3, 1, 2, 3, 4 } as Int64[]
	var ndl = { 1, 2, 3 } as Int64[]
	if algo.find_end( hay.view( ), ndl.view( ) ).value( ) <> 3 then
		return 9
	endif
	if algo.find_end( hay, empty ).value( ) <> hay.size( ) then
		return 10
	endif
	if algo.find_end( hay, { 2, 4 } as Int64[] ).has_value( ) then
		return 11
	endif
	if algo.find_end( { 11, 12, 21, 22 } as Int64[], { 1, 2 } as Int64[], function( x as Int64, y as Int64 ) ( x % 10 = y ) ).value( ) <> 2 then
		return 12
	endif

	' clamp (default and custom comparator)
	if algo.clamp( 5, 0, 10 ) <> 5 or algo.clamp( -3, 0, 10 ) <> 0 or algo.clamp( 42, 0, 10 ) <> 10 then
		return 13
	endif
	if algo.clamp( 5, 10, 0, function( x as Int64, y as Int64 ) x > y ) <> 5 then
		return 14
	endif
	if algo.clamp( 15, 10, 0, function( x as Int64, y as Int64 ) x > y ) <> 10 then
		return 15
	endif

	' copy_backward (right-aligned into dest)
	var dst = { 0, 0, 0, 0, 0 } as Int64[]
	var cb = algo.copy_backward( { 7, 8, 9 } as Int64[], dst.mutable_view( ) )
	if cb <> 3 or not algo.equal( dst, { 0, 0, 7, 8, 9 } as Int64[] ) then
		return 16
	endif
	var dst2 = Int64[3]
	var cb2 = algo.copy_backward( { 1, 2, 3 } as Int64[], dst2 )
	if cb2 <> 3 or not algo.equal( dst2, { 1, 2, 3 } as Int64[] ) then
		return 17
	endif

	' fold_right (non-commutative op distinguishes left vs right fold)
	var xs = { 1, 2, 3 } as Int64[]
	' fold_right: 1 - (2 - (3 - 0)) = 2
	var fr = algo.fold_right( xs, 0 as Int64, function( elem as Int64, acc as Int64 ) elem - acc )
	if fr <> 2 then
		return 18
	endif
	if algo.fold_right( empty, 42 as Int64, function( elem as Int64, acc as Int64 ) elem + acc ) <> 42 then
		return 19
	endif

	return 0
endfunction

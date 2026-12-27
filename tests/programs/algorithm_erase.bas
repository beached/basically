' EXPECT: exit 0
' Tests for std.algorithm.erase, erase_if, dedup and HashMap/HashSet.erase_if,
' including move-only non-default-constructible types and custom .erase_if opt-in.
import std.algorithm
import std.hash_map

alias algo = std.algorithm

' Move-only AND no default constructor
class StrictItem
	var id as Int64
	private var h as Handle

	function StrictItem( id as Int64 )
		self.id = id
	endfunction
endclass

class CustomBag
	var items = { 1, 2, 3, 4, 5 } as Int64[]
	var custom_calls = 0 as Int64

	function erase_if( of F )( pred as F ) as Int64
		custom_calls = custom_calls + 1
		return algo.erase_if( items, pred )
	endfunction
endclass

function Main( ) as Int32
	' erase on dynamic array
	var a = { 1, 2, 3, 2, 4, 2, 5 } as Int64[]
	var removed = algo.erase( a, 2 )
	if removed <> 3 or not algo.equal( a, { 1, 3, 4, 5 } as Int64[] ) then
		return 1
	endif
	if algo.erase( a, 99 ) <> 0 or a.size( ) <> 4 then
		return 2
	endif

	' erase_if on dynamic array
	var b = { 1, 2, 3, 4, 5, 6 } as Int64[]
	var eb = algo.erase_if( b, function( x as Int64 ) ( x % 2 <> 0 ) )
	if eb <> 3 or not algo.equal( b, { 2, 4, 6 } as Int64[] ) then
		return 3
	endif

	' erase_if on move-only, non-default-constructible elements
	var strict as StrictItem[]
	strict.append( StrictItem( 1 ) )
	strict.append( StrictItem( 2 ) )
	strict.append( StrictItem( 3 ) )
	strict.append( StrictItem( 4 ) )
	var es = algo.erase_if( strict, function( item as StrictItem ) ( item.id % 2 = 0 ) )
	if es <> 2 or strict.size( ) <> 2 or strict[0].id <> 1 or strict[1].id <> 3 then
		return 4
	endif

	' dedup (default and custom eq)
	var d = { 1, 1, 2, 2, 2, 3, 1, 1 } as Int64[]
	var dd = algo.dedup( d )
	if dd <> 4 or not algo.equal( d, { 1, 2, 3, 1 } as Int64[] ) then
		return 5
	endif
	var d2 = { 10, 12, 21, 29, 30 } as Int64[]
	var dd2 = algo.dedup( d2, function( x as Int64, y as Int64 ) ( x / 10 = y / 10 ) )
	if dd2 <> 2 or not algo.equal( d2, { 10, 21, 30 } as Int64[] ) then
		return 6
	endif

	' HashMap.erase_if and std.algorithm.erase_if( map, pred )
	var ages as std.HashMap( of String, Int64 )
	ages["Ann"] = 41
	ages["Bob"] = 17
	ages["Cy"] = 30
	ages["Dan"] = 15
	var m_removed = algo.erase_if( ages, function( _ as String, age as Int64 ) age < 18 )
	if m_removed <> 2 or ages.size( ) <> 2 or not ages.contains( "Ann" ) or not ages.contains( "Cy" ) or ages.contains( "Bob" ) then
		return 7
	endif

	' HashSet.erase_if and std.algorithm.erase_if( set, pred )
	var nums as std.HashSet( of Int64 )
	for i = 1 to 7
		_ = nums.insert( i )
	next
	var s_removed = algo.erase_if( nums, function( x as Int64 ) ( x % 2 = 0 ) )
	if s_removed <> 3 or nums.size( ) <> 3 or nums.contains( 2 ) or not nums.contains( 3 ) then
		return 8
	endif

	' Custom .erase_if opt-in
	var bag = CustomBag( )
	var bag_removed = algo.erase_if( bag, function( x as Int64 ) x > 3 )
	if bag_removed <> 2 or bag.custom_calls <> 1 or not algo.equal( bag.items, { 1, 2, 3 } as Int64[] ) then
		return 9
	endif

	return 0
endfunction

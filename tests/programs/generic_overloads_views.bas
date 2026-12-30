' EXPECT: exit 0
' The members of MutableView that change which elements it has, the _if
' functions of Char8View, and going through the bits of a view
import std.bitset
import std.char8_view

unsafe function Main( ) as Int32
	var values = { 1, 2, 3, 4, 5, 6 } as Int64[]
	var view = values.mutable_view( )
	if view.front( ) <> 1 or view.back( ) <> 6 then
		return 1
	endif
	if view.pop_front( ) <> 1 or view.pop_back( ) <> 6 then
		return 2
	endif
	view.remove_prefix( 1 )
	view.remove_suffix( 1 )
	if view.size( ) <> 2 or view[0] <> 3 or view[1] <> 4 then
		return 3
	endif

	readonly var text = "ab,cd"
	readonly var comma = function( c as Char8 ) ( c = ",".code_units( )[0] )
	readonly var letter = function( c as Char8 ) ( c <> ",".code_units( )[0] )
	var s = std.Char8View( text )
	if s.pop_front_until_if( comma ).size( ) <> 2 or s.size( ) <> 2 then
		return 10
	endif
	s = std.Char8View( text )
	if s.try_pop_front_until_if( comma ).value( ).size( ) <> 2 then
		return 11
	endif
	s = std.Char8View( text )
	if s.pop_back_until_if( comma ).size( ) <> 2 or s.size( ) <> 2 then
		return 12
	endif
	s = std.Char8View( text )
	if s.try_pop_back_until_if( comma ).value( ).size( ) <> 2 then
		return 13
	endif
	s = std.Char8View( text )
	if s.pop_back_while_if( letter ).size( ) <> 2 or s.size( ) <> 3 then
		return 14
	endif
	s = std.Char8View( text )
	s.remove_prefix_until_if( comma )
	if s.size( ) <> 2 then
		return 15
	endif
	s = std.Char8View( text )
	s.remove_prefix_while_if( letter )
	if s.size( ) <> 3 then
		return 16
	endif
	s = std.Char8View( text )
	s.remove_suffix_until_if( comma )
	if s.size( ) <> 2 then
		return 17
	endif

	var total = 0
	readonly var add = function( n as Int64 )
		total += n
	endfunction
	var word = 10u64
	std.BitView( word ).each_one( add )
	if total <> 4 then
		return 20
	endif
	total = 0
	std.BitView( word ).each_zero( add )
	if total <> 2012 then
		return 21
	endif
	total = 0
	std.MutableBitView( word ).each_one( add )
	if total <> 4 then
		return 22
	endif
	total = 0
	std.MutableBitView( word ).each_zero( add )
	if total <> 2012 then
		return 23
	endif
	var bits = std.DynamicBitset( 4 )
	bits.set( 1 )
	total = 0
	bits.each_zero( add )
	if total <> 5 then
		return 24
	endif
	return 0
endfunction

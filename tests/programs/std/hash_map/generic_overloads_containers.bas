' EXPECT: exit 0
' HashMap and HashSet members, printing with a standard stream, and going on
' from a task whose work has no result
import std.hash_map
import std.task

unsafe function Main( ) as Int32
	var map as std.HashMap( of String, Int64 )
	map["ab"] = 4
	var key = { "a".code_units( )[0], "b".code_units( )[0] } as Char8[]
	if map.value_or( key, 0 ) <> 4 or map.value_or( { key[0] } as Char8[], 9 ) <> 9 then
		return 1
	endif
	readonly var add = function( value as Int64 mutable )
		value += 1
	endfunction
	map.update_or_insert( "ab", 10, add )
	map.update_or_insert( "cd", 10, add )
	if map["ab"] <> 5 or map["cd"] <> 11 then
		return 2
	endif

	var set as std.HashSet( of Int64 )
	if not set.is_empty( ) then
		return 10
	endif
	set.reserve( 8 )
	_ = set.insert( 2 )
	_ = set.insert( 3 )
	var total = 0
	set.each( function( value as Int64 )
		total += value
	endfunction )
	var other as std.HashSet( of Int64 )
	if total <> 5 or not ( set <> other ) then
		return 11
	endif
	set.clear( )
	if not set.is_empty( ) or set <> other then
		return 12
	endif

	std.io.out.print( "{} {}\n", "printed", 1 )

		var mine = std.task.recover( std.task.run( function( )
			throw 7
		endfunction ), function( )
		endfunction )
		_ = std.task.wait( mine )
	return 0
endfunction
' OUTPUT: printed 1

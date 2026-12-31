' EXPECT: exit 0
' std.refl.is_readonly queries whether a variable, member, expression, or
' reflected member from std.refl.members is read-only at compile time

alias refl = std.refl

class Record
	readonly var id = 0
	var count = 0
	private cache var hits = 0
	private readonly var secret = 1

	function Record( i as Int64, c as Int64 )
		id = i
		count = c
	endfunction

	function check_inside( ) as Boolean
		if not refl.is_readonly( id ) then
			return false
		endif
		if refl.is_readonly( count ) then
			return false
		endif
		if refl.is_readonly( hits ) then
			return false
		endif
		if not refl.is_readonly( secret ) then
			return false
		endif
		readonly var ro_copy = Record( 1, 2 )
		' A cache var on a readonly object is still mutable
		if refl.is_readonly( ro_copy.hits ) then
			return false
		endif
		if not refl.is_readonly( ro_copy.count ) then
			return false
		endif
		return true
	endfunction
endclass

function Main( args as String[] ) as Int32
	const c = 42
	var mut_x = 10
	readonly var ro_x = 20

	' Locals, constants, temporaries, and Main args
	if not refl.is_readonly( c ) then
		return 1
	endif
	if refl.is_readonly( mut_x ) then
		return 2
	endif
	if not refl.is_readonly( ro_x ) then
		return 3
	endif
	if not refl.is_readonly( args ) then
		return 4
	endif
	if not refl.is_readonly( mut_x + 1 ) then
		return 5
	endif

	' Objects and members
	var rec = Record( 7, 100 )
	readonly var ro_rec = Record( 8, 200 )
	if not refl.is_readonly( rec.id ) then
		return 6
	endif
	if refl.is_readonly( rec.count ) then
		return 7
	endif
	if not refl.is_readonly( ro_rec.count ) then
		return 8
	endif
	if not rec.check_inside( ) then
		return 9
	endif

	' Arrays and elements
	var arr = { 1, 2, 3 }
	readonly var ro_arr = { 4, 5, 6 }
	if refl.is_readonly( arr[0] ) then
		return 10
	endif
	if not refl.is_readonly( ro_arr[0] ) then
		return 11
	endif

	' Static branching inside foreach over std.refl.members
	var ro_count = 0
	var mut_count = 0
	foreach m in refl.members( Record )
		if refl.is_readonly( m ) then
			ro_count += 1
		else
			mut_count += 1
			refl.member( rec, m ) += 5
		endif
	next
	if ro_count <> 1 or mut_count <> 1 or rec.count <> 105 then
		return 12
	endif

	' Can be used in a const expression
	const x_is_ro = refl.is_readonly( ro_x )
	const y_is_ro = refl.is_readonly( mut_x )
	if not x_is_ro or y_is_ro then
		return 13
	endif

	' Avoid unused warnings
	_ = ro_rec.id
	_ = arr
	_ = ro_arr
	_ = args.size( )
	return 0
endfunction

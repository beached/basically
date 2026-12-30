' EXPECT: exit 0
' The default operators of the prelude, and those that take a BigInt on the
' right of another kind of integer, and as_exact_signed
import std.bigint

class Tally
	var total = 0

	function Tally( )
	endfunction

	function Tally( readonly value as Int64 )
		total = value
	endfunction
endclass

operator -( lhs as Tally, rhs as Int64 ) as Tally
	return Tally( lhs.total - rhs )
endoperator

operator *( lhs as Tally, rhs as Int64 ) as Tally
	return Tally( lhs.total * rhs )
endoperator

operator %( lhs as Tally, rhs as Int64 ) as Tally
	return Tally( lhs.total % rhs )
endoperator

function Main( ) as Int32
	readonly var t = Tally( 5 )
	if ( +t ).total <> 5 then
		return 1
	endif
	readonly var v = std.simd.Int32x4( 3 )
	if not std.simd.all( -v = std.simd.Int32x4( -3 ) ) then
		return 2
	endif
	var u = Tally( 20 )
	u -= 2
	u *= 3
	u %= 10
	if u.total <> 4 then
		return 3
	endif

	if 4u8.as_exact_signed( ) <> 4i8 then
		return 4
	endif

	readonly var two = std.BigInt( 2 )
	readonly var six = std.BigInt( 6 )
	if ( 12 / two ) as String <> "6" or ( 12 & six ) as String <> "4" or ( 9 | six ) as String <> "15" then
		return 10
	endif
	if ( 1 <=> two ) >= 0 or not ( 2 = two ) or not ( 1 < two ) or not ( 3 > two ) then
		return 11
	endif
	if not ( two <= 2 ) or not ( six >= 6 ) then
		return 12
	endif
	return 0
endfunction

' EXPECT: exit 0
' OUTPUT: none none none
' OUTPUT: 0 [low <= high] [none]
' OUTPUT: 1 [high < 100] [high is 200, 100% over 99]
' OUTPUT: 2 [low >= 0] [low must not be negative, é]
' std.refl.check_class_invariants gives the first clause that does not hold,
' and stops nothing
class Range
	private var low = 0
	private var high = 10

	invariant( low <= high )
	invariant( high < 100, "high is {}, 100% over {}", high, 99 )
	invariant( low >= 0, "low must not be negative, é" )

	function Range( )
	endfunction
endclass

class Plain
	var x = 0
endclass

function Text( readonly failure as Optional( of std.refl.InvariantFailure ) ) as String
	if not failure.has_value( ) then
		return "none"
	endif
	var why = failure.value( )
	return std.format( "{} [{}] [{}]", why.position, why.check, why.message.value_or( "none" ) )
endfunction

function Set( range as Range mutable, low as Int64, high as Int64 )
	foreach m in std.refl.all_members( Range )
		when m.name = "low" then
			std.refl.member( range, m ) = low
		else
			std.refl.member( range, m ) = high
		endwhen
	next
endfunction

function Main( ) as Int32
	var range = Range( )
	std.io.println( "{} {} {}", Text( std.refl.check_class_invariants( range ) ), Text( std.refl.check_class_invariants( Plain( ) ) ), Text( std.refl.check_class_invariants( 3 ) ) )
	Set( range, 50, 10 )
	std.io.println( "{}", Text( std.refl.check_class_invariants( range ) ) )
	Set( range, 0, 200 )
	std.io.println( "{}", Text( std.refl.check_class_invariants( range ) ) )
	Set( range, -5, 10 )
	std.io.println( "{}", Text( std.refl.check_class_invariants( range ) ) )
	return 0
endfunction

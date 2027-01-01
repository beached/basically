' EXPECT: exit 0
' FLAGS: --allow-reserved
' OUTPUT: true false false true true
' std.refl.holds_invariant, which the std libraries use for objects that they
' fill in.  It runs the invariants, and stops nothing
class Range
	private var low = 0
	private var high = 10

	invariant( low <= high )
	invariant( high < 100, "high is {}", high )

	function Range( )
	endfunction

	function Break( to_low as Boolean )
		if to_low then
			low = 50
		else
			high = 200
		endif
	endfunction
endclass

class Plain
	var x = 0
endclass

function Main( ) as Int32
	var fine = Range( )
	var first = std.refl.holds_invariant( fine )
	var broken = Range( )
	foreach m in std.refl.all_members( Range )
		when m.name = "low" then
			std.refl.member( broken, m ) = 50
		endwhen
	next
	var second = std.refl.holds_invariant( broken )
	var high = Range( )
	foreach m in std.refl.all_members( Range )
		when m.name = "high" then
			std.refl.member( high, m ) = 200
		endwhen
	next
	var third = std.refl.holds_invariant( high )
	std.io.println( "{} {} {} {} {}", first, second, third, std.refl.holds_invariant( Plain( ) ), std.refl.holds_invariant( 3 ) )
	return 0
endfunction

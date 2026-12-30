' EXPECT: exit 0
' OUTPUT: 3, ab, cannot add
' OUTPUT: true false
' OUTPUT: 42 abab
' OUTPUT: true false
' OUTPUT: false false true
' OUTPUT: length 3, no length
' OUTPUT: true false true
' std.refl.is_valid: operators, methods, conversions, undeclared names, generic
' functions whose body does not check for a type (and that still work for
' other types afterwards), an IF on it, and a valid inside one
alias refl = std.refl

class Rope
	var text = "abc"

	function Length( ) as Int64
		return 3
	endfunction
endclass

class Plain
	var n = 1
endclass

function Doubled( value )
	return value + value
endfunction

function Total( a, b )
	if refl.is_valid( a + b ) then
		return ( a + b ) as String
	endif
	return "cannot add"
endfunction

function Inner( value ) as Boolean
	return refl.is_valid( value.Length( ) )
endfunction

function Measure( value ) as String
	if refl.is_valid( value.Length( ) ) then
		return "length " + value.Length( ) as String
	endif
	return "no length"
endfunction

function Main( ) as Int32
	var r as Rope
	var p as Plain
	std.io.println( "{}, {}, {}", Total( 1, 2 ), Total( "a", "b" ), Total( r, p ) )
	std.io.dumpln( " ", refl.is_valid( Doubled( 2 ) ), refl.is_valid( Doubled( p ) ) )
	std.io.dumpln( " ", Doubled( 21 ), Doubled( "ab" ) )
	std.io.dumpln( " ", refl.is_valid( r.Length( ) ), refl.is_valid( p.Length( ) ) )
	std.io.dumpln( " ", refl.is_valid( nothing_here ), refl.is_valid( p as String ), refl.is_valid( 1 as String ) )
	std.io.println( "{}, {}", Measure( r ), Measure( p ) )
	' A valid inside a function that a valid checks
	std.io.dumpln( " ", refl.is_valid( Inner( p ) ), Inner( p ), Inner( r ) )
	return 0
endfunction

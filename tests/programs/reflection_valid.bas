' EXPECT: exit 0
' OUTPUT: 3, ab, cannot add
' OUTPUT: TRUE FALSE
' OUTPUT: 42 abab
' OUTPUT: TRUE FALSE
' OUTPUT: FALSE FALSE TRUE
' OUTPUT: length 3, no length
' OUTPUT: TRUE FALSE TRUE
' std.refl.valid: operators, methods, conversions, undeclared names, generic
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
	if refl.valid( a + b ) then
		return ( a + b ) as String
	endif
	return "cannot add"
endfunction

function Inner( value ) as Boolean
	return refl.valid( value.Length( ) )
endfunction

function Measure( value ) as String
	if refl.valid( value.Length( ) ) then
		return "length " + value.Length( ) as String
	endif
	return "no length"
endfunction

function Main( args as String[] ) as Int32
	var r as Rope
	var p as Plain
	std.io.println( Total( 1, 2 ) + ", " + Total( "a", "b" ) + ", " + Total( r, p ) )
	std.io.println( refl.valid( Doubled( 2 ) ) as String + " " + refl.valid( Doubled( p ) ) as String )
	std.io.println( Doubled( 21 ) as String + " " + Doubled( "ab" ) )
	std.io.println( refl.valid( r.Length( ) ) as String + " " + refl.valid( p.Length( ) ) as String )
	std.io.println( refl.valid( nothing_here ) as String + " " + refl.valid( p as String ) as String + " " + refl.valid( 1 as String ) as String )
	std.io.println( Measure( r ) + ", " + Measure( p ) )
	' A valid inside a function that a valid checks
	std.io.println( refl.valid( Inner( p ) ) as String + " " + Inner( p ) as String + " " + Inner( r ) as String )
	return 0
endfunction

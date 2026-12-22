' EXPECT: exit 0
' OUTPUT: 7 10 0 10
' OUTPUT: FALSE
' OUTPUT: TRUE
' OUTPUT: bye
' A WHERE, a CONST, an operator and a destructor in a generic class
function IsOrdered( T as Type const ) as Boolean
	return std.refl.valid( std.refl.value( T ) < std.refl.value( T ) )
endfunction
class Sorted( of T ) where IsOrdered( T )
	private var items as T[]
	const Limit = 10
	function Sorted( )
	endfunction
	function Sorted( first as T )
		items.Append( first )
	endfunction
	function ~Sorted( )
		std.io.PrintLn( "bye" )
	endfunction
	operator []( n as Int64 ) as T
		return items[n]
	endoperator
	function Max( ) as Int64
		return Limit
	endfunction
	function Zero( ) as T
		var f = function( ) as T
			return T( )
		endfunction
		return f( )
	endfunction
endclass
class P
	var x = 1
endclass
function Main( args as String[] ) as Int32
	var s = Sorted( of Int32 )( 7 )
	std.io.PrintLn( ( s[0] ) as String + " " + ( s.Max( ) ) as String + " " + ( s.Zero( ) ) as String + " " + ( Sorted.Limit ) as String )
	std.io.PrintLn( ( std.refl.valid( Sorted( of P )( ) ) ) as String )
	std.io.PrintLn( ( std.refl.valid( Sorted( of String )( ) ) ) as String )
	return 0
endfunction

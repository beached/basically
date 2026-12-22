' EXPECT: exit 0
' OUTPUT: 2 nothing
' OUTPUT: 5 FALSE constant
' OUTPUT: 40
' OUTPUT: FALSE 5
' OUTPUT: gone, a long enough name to be on the heap
' OUTPUT: 9
' OUTPUT: TRUETRUE
' OUTPUT: FALSE
' OUTPUT: FALSETRUE
' OUTPUT: free 1
' OUTPUT: replaced
' OUTPUT: took 2 FALSE
' OUTPUT: free 3
' OUTPUT: cleared
' OUTPUT: {one, nothing, nothing}
' OUTPUT: deep Optional( of Optional( of String ) )
' OUTPUT: {1, 2}
' OUTPUT: free 2
' Optional( of T ): a value that can be absent
class Res
	private var h as Handle
	var id = 0 as Int32
	unsafe function Res( n as Int32 )
		id = n
	endfunction
	function ~Res( )
		std.io.PrintLn( "free " + id as String )
	endfunction
endclass
class NoDefault
	var n as Int64
	function NoDefault( n as Int64 )
		self.n = n
	endfunction
endclass
class Settings
	var name as Optional( of String )
	var limit = std.Some( 5 )
	var other as Optional( of NoDefault )
endclass
function Find( of T )( values as T[], wanted as T ) as Optional( of Int64 ) where std.refl.valid( std.refl.value( T ) = std.refl.value( T ) )
	for i = 0 to values.Size( )
		if values[i] = wanted then
			return std.Some( i )
		endif
	next
	return Optional( of Int64 )( )
endfunction
function Half( n as Int64 ) as Optional( of Int64 )
	if n % 2 = 0 then
		return std.Some( n / 2 )
	endif
	return Optional( of Int64 )( )
endfunction
const Known = Half( 10 )
const Unknown = Half( 3 )
const Words = Optional( of String )( "constant" )
function Make( n as Int32 ) as Optional( of Res )
	return std.Some( Res( n ) )
endfunction
function Main( args as String[] ) as Int32
	std.io.PrintLn( Find( { 4, 5, 6 }, 6 ) as String + " " + Find( { "a" }, "b" ) as String )
	std.io.PrintLn( Known.Value( ) as String + " " + Unknown.HasValue( ) as String + " " + Words.Value( ) )
	std.io.PrintLn( Half( 8 ).ValueOr( 0 ) as String + Half( 7 ).ValueOr( 0 ) as String )
	var s as Settings
	std.io.PrintLn( s.name.HasValue( ) as String + " " + s.limit.Value( ) as String )
	s.name = std.Some( "a long enough name to be on the heap" )
	var t = s
	s.name.Clear( )
	std.io.PrintLn( s.name.ValueOr( "gone" ) + ", " + t.name.Value( ) )
	s.other = std.Some( NoDefault( 9 ) )
	std.io.PrintLn( s.other.Value( ).n as String )
	std.io.PrintLn( ( std.Some( 1 ) = std.Some( 1 ) ) as String + ( std.Some( 1 ) <> Optional( of Int64 )( ) ) as String )
	std.io.PrintLn( std.refl.valid( std.Some( NoDefault( 1 ) ) = std.Some( NoDefault( 1 ) ) ) as String )
	std.io.PrintLn( std.refl.copyable( Optional( of Res ) ) as String + std.refl.copyable( Optional( of String ) ) as String )
	var r = Make( 1 )
	r = Make( 2 )
	std.io.PrintLn( "replaced" )
	var taken = r.Take( )
	std.io.PrintLn( "took " + taken.id as String + " " + r.HasValue( ) as String )
	r = Make( 3 )
	r.Clear( )
	std.io.PrintLn( "cleared" )
	var many as Optional( of String )[]
	many.Append( std.Some( "one" ) )
	many.Append( Optional( of String )( ) )
	many.Resize( 3 )
	std.io.PrintLn( "{}", many )
	var nested = std.Some( std.Some( "deep" ) )
	std.io.PrintLn( nested.Value( ).Value( ) + " " + std.refl.typename( nested ) )
	var list = std.Some( { 1, 2 } )
	std.io.PrintLn( list as String )
	return 0
endfunction

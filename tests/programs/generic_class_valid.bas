' EXPECT: exit 0
' OUTPUT: sumnonesumnone
' OUTPUT: FALSEFALSE
' OUTPUT: FALSE
' OUTPUT: 1
' OUTPUT: 0
' OUTPUT: big
' OUTPUT: 1Bag( of Bag( of Int32 ) )
' OUTPUT: 00
' Asking about generic classes that do and do not check
class Leaf
	var x = 1
endclass
class Bag( of T )
	private var items as T[]
	private cache var hits = 0
	function Add( v as T )
		items.Append( v )
	endfunction
	function Sum( ) as T
		var total = T( )
		foreach i in items
			total = total + i
		next
		return total
	endfunction
	operator ()( n as Int64 ) as T
		return items[n]
	endoperator
endclass
class Bad( of T )
	var x as T
	var y = Nope( 1 )
endclass
class BadDtor( of T )
	var x as T
	function ~BadDtor( )
		x.Nope( )
	endfunction
endclass
class Safe( of T )
	function Get( n as Int32 ) as T
		if n > 1 then
			throw "big"
		endif
		return T( )
	endfunction
endclass
class Tree( of T )
	var kids as Tree( of T )[]
	var pair as Two( of T )[]
endclass
class Two( of T )
	var t as Tree( of T )
endclass
function HasSum( T as Type const ) as Boolean
	return std.refl.valid( Bag( of T )( ).Sum( ) )
endfunction
function Best( T as Type const ) as String where HasSum( T )
	return "sum"
endfunction
function Best( T as Type const ) as String
	return "none"
endfunction
const Table = Bag( of Int32 )( ).Sum( )
function Main( args as String[] ) as Int32
	std.io.PrintLn( Best( Int32 ) + Best( Leaf ) + Best( Int32 ) + Best( Leaf ) )
	std.io.PrintLn( std.refl.valid( Bad( of Int32 )( ) ) as String + std.refl.valid( BadDtor( of Int32 )( ) ) as String )
	std.io.PrintLn( std.refl.valid( Bad( of Int32 )( ) ) as String )
	var b as Bag( of Leaf )
	b.Add( Leaf( ) )
	std.io.PrintLn( b( 0 ).x as String )
	var s as Safe( of Int32 )
	try
		std.io.PrintLn( s.Get( 1 ) as String )
		std.io.PrintLn( s.Get( 2 ) as String )
	catch( e as String )
		std.io.PrintLn( e )
	endtry
	var t as Tree( of String )
	t.kids.Append( Tree( of String )( ) )
	var u = t
	std.io.PrintLn( u.kids.Size( ) as String + std.refl.typename( Bag( of Bag( of Int32 ) ) ) )
	const k = Safe( of Int32 )( ).Get( 0 )
	std.io.PrintLn( k as String + Table as String )
	return 0
endfunction

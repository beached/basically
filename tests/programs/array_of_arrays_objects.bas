' EXPECT: exit 0
' OUTPUT: ~2 ~1 ~1 
' OUTPUT: 54
' OUTPUT: 443
' OUTPUT: 3232
' OUTPUT: 23
' OUTPUT: 4
' OUTPUT: Int32[][][] String[const 2][][] TRUETRUE
' OUTPUT: 4
' OUTPUT: thrown
' Arrays of arrays of objects, recursive classes, constants and rows of the same array
class Owner( of T )
	var item as T
	function Owner( v as T )
		item = v
	endfunction
	function ~Owner( )
		std.io.Print( "~" + item as String + " " )
	endfunction
endclass
class Tree
	var children as Tree[][]
	var n = 0
	function Count( ) as Int64
		var total = 1
		foreach level in children
			foreach c in level
				total = total + c.Count( )
			next
		next
		return total
	endfunction
endclass
class Both
	var a as Int32[][]
	var b as String[const 2][]
endclass
function Evens( n as Int64 ) as Int64[][]
	var result as Int64[][]
	for i = 0 to n
		var row as Int64[]
		for j = 0 to i
			row.Append( j * 2 )
		next
		result.Append( row )
	next
	return result
endfunction
const evens = Evens( 4 )
function Change( row as Int64[] mutable, all as Int64[][] ) as Int64
	row.Append( 100 )
	return all[1].Size( )
endfunction
function Tail( rows as Int64[][] ) as Int64[]
	return rows[rows.Size( ) - 1]
endfunction
function Main( args as String[] ) as Int32
	if true then
		var x as Owner( of Int64 )[][]
		x.Append( { Owner( of Int64 )( 1 ) } )
		x.Append( x[0] )
		x.Append( { } )
		x[2].Append( Owner( of Int64 )( 2 ) )
	endif
	std.io.PrintLn( "" )
	var t = Tree( )
	t.children = { { Tree( ), Tree( ) }, { }, { Tree( ) } }
	t.children[0][1].children = { { Tree( ) } }
	var u = t
	u.children[2].Clear( )
	std.io.PrintLn( t.Count( ) as String + u.Count( ) as String )
	std.io.PrintLn( evens.Size( ) as String + evens[3][2] as String + Tail( evens ).Size( ) as String )
	' Rows of the same array
	var a = evens as Int64[][]
	a[0] = a[3]
	a[1].AppendAll( a[1] )
	a.Append( a[2] )
	a[2].Append( a[2][1] )
	std.io.PrintLn( a[0].Size( ) as String + a[1].Size( ) as String + a[2].Size( ) as String + a[4].Size( ) as String )
	std.io.PrintLn( Change( a[1], a ) as String + a[1].Size( ) as String )
	foreach row in a
		row.Append( 1 )
	next
	std.io.PrintLn( a[0].Size( ) as String )
	foreach m in std.refl.members( Both )
		var v as std.refl.typeof( m )[]
		std.io.Print( std.refl.typename( std.refl.typeof( v ) ) + " " )
	next
	std.io.PrintLn( std.refl.sendable( Both[] ) as String + std.refl.copyable( Int32[][] ) as String )
	var k = 3
	var fs = { { function( ) k + 1 } }
	std.io.PrintLn( fs[0][0]( ) as String )
	try
		throw { { "thrown" } }
	catch( e as String[][] )
		std.io.PrintLn( e[0][0] )
	endtry
	return 0
endfunction

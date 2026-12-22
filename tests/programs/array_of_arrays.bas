' EXPECT: exit 0
' OUTPUT: [1 2 ][][3 ] [7 5 8 ][6 ][3 ][9 ]
' OUTPUT: [1 2 ][][3 ]Int32[][]Int32[][]
' OUTPUT: [1 2 ][4 ][3 ][1 2 3 ][][4 ][é b ][c ]
' OUTPUT: 2204
' OUTPUT: [][][1 ][0 6 ][5 6 ]
' OUTPUT: 42
' OUTPUT: [10 11 ][3 ][2 ][1 ][10 11 ][10 11 ][3 ][2 ][1 ][10 11 ][][][3 ][2 ]
' OUTPUT: [0 ][0 ]1
' OUTPUT: x1
' OUTPUT: [1 ]
' OUTPUT: 37123
' OUTPUT: popped 3 ~2 ~1 cleared
' OUTPUT: ~3 
' OUTPUT: [0 é ][1 é ][2 é ]
' Arrays whose elements are arrays
const table = { { 1, 2, 3 }, { }, { 4 } }
const names = { { "é", "b" }, { "c" } }
alias Row = Int32[]
class Res
	private var h as Handle
	var id = 0
	unsafe function Res( n as Int64 )
		id = n
	endfunction
	function ~Res( )
		if id > 0 then
			std.io.Print( "~" + id as String + " " )
		endif
	endfunction
endclass
class Grid
	var rows as Int64[][]
	function Grid( w as Int64, h as Int64 )
		rows = Int64[][h]( Int64[w] )
	endfunction
	function Sum( ) as Int64
		var total = 0
		foreach row in rows
			foreach cell in row
				total = total + cell
			next
		next
		return total
	endfunction
endclass
class Stack( of T )
	private var items as T[]
	function Push( value as T )
		items.Append( value )
	endfunction
	function Pop( ) as T
		return items.Pop( )
	endfunction
endclass
function Show( of T )( rows as T[][] ) as String
	var result = ""
	foreach row in rows
		result = result + "["
		foreach x in row
			result = result + x as String + " "
		next
		result = result + "]"
	next
	return result
endfunction
function Grow( rows as Int32[][] mutable )
	rows.Append( { 9 } )
	rows[0].Append( 8 )
	rows[0][0] = 7
endfunction
function First( of T )( xs as T[] ) as T
	return xs[0]
endfunction
function Main( args as String[] ) as Int32
	var a as Int32[][]
	a.Append( { 1, 2 } )
	a.Append( { } )
	a.Append( { 3 } )
	var b = a
	b[0][1] = 5
	b[1].Append( 6 )
	Grow( b )
	std.io.PrintLn( Show( a ) + " " + Show( b ) )
	var row = a as Row[]
	std.io.PrintLn( Show( row ) + std.refl.typename( std.refl.typeof( row ) ) + std.refl.typename( std.refl.elementtype( Int32[][][] ) ) )
	' Literals, constants and creation
	var l = { { 1, 2 }, { }, { 3 } }
	l[1].Append( 4 )
	std.io.PrintLn( Show( l ) + Show( table ) + Show( names ) )
	var deep = { { { 1 }, { 2, 3 } }, { } } as Int32[][][]
	deep[1].Append( { 4 } )
	deep[0][1][0] = 20
	std.io.PrintLn( deep.Size( ) as String + deep[0][1][0] as String + deep[1][0][0] as String )
	var made = Int32[][3]
	made[2].Append( 1 )
	var filled = Int32[][2]( { 5, 6 } )
	filled[0][0] = 0
	std.io.PrintLn( Show( made ) + Show( filled ) )
	var g = Grid( 3, 2 )
	g.rows[1][2] = 40
	g.rows[0][0] = 2
	std.io.PrintLn( g.Sum( ) as String )
	' Methods
	var m = { { 1 }, { 2 }, { 3 }, { 4 } }
	m.Reverse( )
	m.Insert( 1, { 10, 11 } )
	m.Remove( 0 )
	m.Append( m[0] )
	m.AppendAll( m )
	m.Resize( 12 )
	std.io.PrintLn( Show( m ) + Show( m.Slice( 1, 2 ) ) )
	m.Fill( { 0 } )
	m.Resize( 2 )
	Swap( m[0], m[1] )
	std.io.PrintLn( Show( m ) + m.Pop( ).Size( ) as String )
	' Generic classes and functions
	var s as Stack( of String[] )
	s.Push( { "x", "é" } )
	s.Push( { "z" } )
	s.Pop( )
	std.io.PrintLn( First( s.Pop( ) ) + First( First( a ) ) as String )
	var o = std.Some( { { 1 } } )
	std.io.PrintLn( Show( o.Value( ) ) )
	' Fixed arrays inside, and of arrays
	var points as Int32[const 2][]
	points.Append( { 1, 2 } )
	points.Append( { 3, 4 } )
	points[1][0] = 30
	var total = 0
	foreach p in points
		total = total + p[0] + p[1]
	next
	var buckets as String[][const 3]
	buckets[1].Append( "one" )
	var copy = buckets
	copy[1].Append( "two" )
	std.io.PrintLn( total as String + buckets[1].Size( ) as String + copy[1].Size( ) as String + copy.Size( ) as String )
	' What can only be moved
	if true then
		var rs as Res[][]
		var r1 as Res[]
		r1.Append( Res( 1 ) )
		r1.Append( Res( 2 ) )
		rs.Append( r1 )
		rs.Append( { Res( 3 ) } )
		var out = rs.Pop( )
		std.io.Print( "popped " + out[0].id as String + " " )
		rs[0].Pop( )
		rs.Clear( )
		std.io.PrintLn( "cleared" )
	endif
	std.io.PrintLn( "" )
	' All of tasks that give arrays
	var tasks as Task( of String[] )[]
	for i = 0 to 3
		tasks.Append( std.task.Run( function( ) { i as String, "é" } ) )
	next
	std.io.PrintLn( Show( std.task.Wait( std.task.All( tasks ) ) ) )
	return 0
endfunction

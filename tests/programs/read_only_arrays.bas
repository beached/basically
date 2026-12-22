' EXPECT: exit 0
' OUTPUT: 10 2 3 4 -5 7 | 1 2 3 4 -5 7 
' OUTPUT: 1 2 3 4 -5 7 | 1 2 3 4 -5 7 9 
' OUTPUT: 100 2 3 4 -5 7 | 1 200 3 4 -5 7 | 1 2 3 4 -5 7 
' OUTPUT: 2 4 6 8 -10 14 
' OUTPUT: 0 2 3 4 -5 7 
' OUTPUT: 1 2 9 9 -5 7 
' OUTPUT: 1 2 3 4 -5 50 7
' OUTPUT: 1 2 0 
' OUTPUT: 7 2 3 4 -5 1 
' OUTPUT: 1 | 1 2 3 4 -5 7 
' OUTPUT: TRUE 0.5 1 2 3 4 -5 7 
' Array literals of constants are in read-only data, which arrays borrow.
' Every way of changing one copies it first, so the data never changes: each
' Fresh( ) is the same.  A missed copy would crash, as the data is read-only
alias simd = std.simd

declare function memset lib "c" ( values as Int64[] mutable, value as Int32, count as UInt64 ) as Handle

const seven = 7

function Fresh( ) as Int64[]
	return { 1, 2, 3, 4, -5, seven }
endfunction

function Show( values as Int64[] ) as String
	var text = ""
	foreach v in values
		text = text + v as String + " "
	next
	return text
endfunction

function ChangeFirst( values as Int64[] mutable )
	values[0] = 100
endfunction

function ChangeCopy( values as Int64[] ) as String
	values[1] = 200
	return Show( values )
endfunction

unsafe function Main( args as String[] ) as Int32
	var a = Fresh( )
	a[0] = 10
	std.io.PrintLn( Show( a ) + "| " + Show( Fresh( ) ) )
	var b = Fresh( )
	var c = b
	c.Append( 9 )
	std.io.PrintLn( Show( b ) + "| " + Show( c ) )
	var d = Fresh( )
	ChangeFirst( d )
	std.io.PrintLn( Show( d ) + "| " + ChangeCopy( Fresh( ) ) + "| " + Show( Fresh( ) ) )
	var e = Fresh( )
	foreach v in e
		v = v * 2
	next
	std.io.PrintLn( Show( e ) )
	var f = Fresh( )
	var unused = memset( f, 0, 8 )
	std.io.PrintLn( Show( f ) )
	var g = Fresh( )
	simd.Store( simd.Int64x2( 9 ), g, 2 )
	std.io.PrintLn( Show( g ) )
	var h = Fresh( )
	var last = h.Pop( )
	h.Append( 50 )
	std.io.PrintLn( Show( h ) + last as String )
	var i = Fresh( )
	i.Resize( 2 )
	i.Resize( 3 )
	std.io.PrintLn( Show( i ) )
	var j = Fresh( )
	Swap( j[0], j[5] )
	std.io.PrintLn( Show( j ) )
	var k = Fresh( )
	k.Clear( )
	k.Append( 1 )
	std.io.PrintLn( Show( k ) + "| " + Show( Fresh( ) ) )
	var flags = { TRUE, FALSE } as Boolean[]
	flags[1] = TRUE
	var floats = { 1.5, 2.5 }
	floats.Insert( 0, 0.5 )
	std.io.PrintLn( flags[1] as String + " " + floats[0] as String + " " + Show( Fresh( ) ) )
	return 0
endfunction

' EXPECT: exit 0
' OUTPUT: 1 2 | class
' OUTPUT: 1 2 | array
' OUTPUT: 1 2 9 | element of element
' OUTPUT: 0 1 2 | two dimensions
' OUTPUT: 1 2 | member of element
' OUTPUT: 0 0 7
' OUTPUT: two 3
' An assignment evaluates left to right: the indices, then the value
function N( x as Int64 ) as Int64
	std.io.print( "{} ", x )
	return x
endfunction

class Box
	var last as Int64

	operator []( _ as Int64 ) as Int64
		return last
	endoperator

	operator []=( _ as Int64, value as Int64 )
		last = value
	endoperator
endclass

class Item
	var value as Int64
endclass

function Advance( position as Int64 mutable ) as Int64
	position = position + 1
	return 7
endfunction

function Take( text as String ) as Int64
	return text.size( )
endfunction

function Main( ) as Int32
	var box = Box( 0 )
	box[N( 1 )] = N( 2 )
	std.io.println( "| class" )
	var values = Int64[4]
	values[N( 1 )] = N( 2 )
	std.io.println( "| array" )
	values[N( 1 )] = values[N( 2 )] + N( 9 )
	std.io.println( "| element of element" )
	var grid = Int64[3, 3]
	grid[N( 0 ), N( 1 )] = N( 2 )
	std.io.println( "| two dimensions" )
	var items = Item[3]
	items[N( 1 )].value = N( 2 )
	std.io.println( "| member of element" )
	var out = Int64[3]
	var position = 2
	out[position] = Advance( position )
	std.io.println( "{} {} {}", out[0], out[1], out[2] )
	var names = String[4]
	var name = "two"
	names[Take( name )] = name
	std.io.println( "{} {}", names[3], names[3].size( ) )
	return 0
endfunction

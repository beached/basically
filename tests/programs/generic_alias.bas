' EXPECT: exit 0
' OUTPUT: Int64[][] std.String[] Int64
' OUTPUT: 10 6
' OUTPUT: 7 2
' OUTPUT: 3 4
' OUTPUT: 2.5
' OUTPUT: 9 hi
' OUTPUT: 5 8
' OUTPUT: 11
' OUTPUT: 6 12
' Generic ALIASes: ALIAS Name( of T ) = Type
class Box( of T )
	alias Item = T
	var value as T
endclass

class Buffer( of T, N as Int64 const )
	var items as T[const N]
endclass

alias Grid( of T ) = T[][]
alias List( of T ) = T[]
' It can use one declared later, and a plain ALIAS can use it
alias Boxes( of T ) = List( of Box( of T ) )
alias Numbers = Grid( of Int64 )
alias Holder( of T ) = Box( of T )
alias Vec( of N as Int64 const ) = Int64[const N]
alias Small( of T ) = Buffer( of T, 4 )
alias Sized( of N as Int64 const ) = Buffer( of Int64, N )
alias Action( of T ) = std.Function( of function( T ) as T )

namespace shapes
	alias Pair( of T ) = T[const 2]
endnamespace

' The T of a class or function can be given to one
class Table( of T )
	var rows as Grid( of T )

	function add( row as List( of T ) )
		var next_rows = List( of T )[self.rows.size( ) + 1]
		var n = 0
		foreach old in self.rows
			next_rows[n] = old
			n += 1
		next
		next_rows[self.rows.size( )] = row
		self.rows = next_rows
	endfunction
endclass

function boxed( of T )( value as T ) as Holder( of T )
	return Holder( of T )( value )
endfunction

function total( of T )( grid as Grid( of T ) ) as T
	var result as T
	foreach row in grid
		foreach item in row
			result += item
		next
	next
	return result
endfunction

function first( of T )( items as List( of T ) ) as T
	return items[0]
endfunction

function unbox( of T )( box as Holder( of T ) ) as T
	return box.value
endfunction

function count( of T )( boxes as Boxes( of T ) ) as Int64
	return boxes.size( )
endfunction

function size_of( of N as Int64 const )( _ as Sized( of N ) ) as Int64
	return N
endfunction

function Main( ) as Int32
	var grid as Numbers
	grid = { { 1, 2 }, { 3, 4 } }
	std.io.dumpln( " ", std.refl.typename( Grid( of Int64 ) ), std.refl.typename( List( of String ) ),
		std.refl.typename( Holder( of Int64 ).Item ) )
	std.io.dumpln( " ", total( grid ), total( Grid( of Int32 )( ) ) + 6 )

	var words as List( of Int64 )
	words = Int64[2]
	words[0] = 7
	std.io.dumpln( " ", first( words ), words.size( ) )

	var vec as Vec( of 3 )
	var pair as shapes.Pair( of Int64 )
	std.io.dumpln( " ", vec.size( ), pair.size( ) + 2 )

	var half = Holder( of Float64 )( 2.5 )
	std.io.dumpln( " ", unbox( half ) )

	var boxes as Boxes( of String )
	boxes = { Box( of String )( "hi" ) }
	std.io.dumpln( " ", unbox( Holder( of Int64 )( 9 ) ), boxes[0].value )

	var sized as Sized( of 5 )
	var small as Small( of Int64 )
	std.io.dumpln( " ", size_of( sized ), size_of( small ) + 4 )

	var add_one = Action( of Int64 )( |x| x + 1 )
	std.io.dumpln( " ", add_one( 10 ) )

	var table = Table( of Int64 )( )
	table.add( { 1, 2, 3 } )
	std.io.dumpln( " ", total( table.rows ), boxed( 12 ).value )
	return 0
endfunction

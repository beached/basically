' std.swap exchanges two values, and std.take moves a value out of where it is,
' leaving that with the default value of its type.  Neither copies the value:
'
'   basically -O2 examples/swap_and_take.bas -o swap_and_take
'   ./swap_and_take

' Sorts in place by exchanging neighbours that are out of order
function bubble_sort( values as String[] mutable )
	for last = values.size( ) - 1 to 1 step -1
		for n = 0 to last - 1
			if values[n + 1] < values[n] then
				std.swap( values[n], values[n + 1] )
			endif
		next
	next
endfunction

' Collects lines, and hands them over in batches
class Batcher
	private var pending as String[]

	function add( line as String )
		pending.append( line )
	endfunction

	' The batch is moved to the caller, and pending is left empty.  Without
	' std.take, the array would be copied and then cleared
	function next_batch( ) as String[]
		return std.take( pending )
	endfunction
endclass

function Main( ) as Int32
	var names = { "pear", "apple", "fig" }
	bubble_sort( names )
	std.io.println( "{} {} {}", names[0], names[1], names[2] )

	var batcher as Batcher
	batcher.add( "first" )
	batcher.add( "second" )
	var batch = batcher.next_batch( )
	std.io.println( "batch of {}, then {}", batch.size( ), batcher.next_batch( ).size( ) )
	return 0
endfunction

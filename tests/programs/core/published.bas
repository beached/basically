' EXPECT: exit 0
' FLAGS: --allow-reserved
' OUTPUT: empty true
' OUTPUT: found two 2 none true
' OUTPUT: shared 40 true 780
' A list that tasks add to and read at the same time.  Each name is added once,
' whichever task gets there first
import std.task

declare function calloc lib "c" ( count as UInt64, size as UInt64 ) as Handle
declare function free lib "c" ( memory as Handle )

class Entry
	var name = ""
	var values as Int64[]
endclass

' The values kept for a name, or -1
unsafe function Find( first as Handle, readonly name as String ) as Int64
	var node = first
	while not std.is_null( node )
		var entry = __BorrowAt( Entry, __ListValue( node ), 1 )
		if entry[0].name = name then
			return entry[0].values[0]
		endif
		node = __ListNext( node )
	wend
	return -1
endfunction

unsafe function Add( head as Handle, readonly name as String, value as Int64 )
	var first = __ListFirst( head )
	if Find( first, name ) >= 0 then
		return
	endif
	var entry = Entry( )
	entry.name = name
	entry.values.append( value )
	var node = __ListNode( entry )
	while not __ListPush( head, node, first )
		if Find( first, name ) >= 0 then
			__ListDiscard( Entry, node )
			return
		endif
	wend
endfunction

unsafe function Name( n as Int64 ) as String
	return "a name long enough to be on the heap, number " + n as String
endfunction

' Adds every name, and reads it back
unsafe function Fill( at as Int64 ) as Int64
	var head = std.sys.to_handle( at )
	var sum = 0
	for n = 0 to 40
		Add( head, Name( n ), n )
		sum = sum + Find( __ListFirst( head ), Name( n ) )
	next
	return sum
endfunction

unsafe function Count( head as Handle ) as Int64
	var count = 0
	var node = __ListFirst( head )
	while not std.is_null( node )
		count = count + 1
		node = __ListNext( node )
	wend
	return count
endfunction

unsafe function Destroy( head as Handle )
	var node = __ListFirst( head )
	while not std.is_null( node )
		var next_node = __ListNext( node )
		__ListDiscard( Entry, node )
		node = next_node
	wend
	free( head )
endfunction

unsafe function Main( ) as Int32
	var head = calloc( 1, 8 )
	std.io.dumpln( " ", "empty", std.is_null( __ListFirst( head ) ) )
	Add( head, "one", 1 )
	Add( head, "two", 2 )
	Add( head, "two", 3 )
	std.io.dumpln( " ", "found two", Find( __ListFirst( head ), "two" ), "none", Find( __ListFirst( head ), "three" ) < 0 )
	Destroy( head )

	var shared = calloc( 1, 8 )
	var at = __HandleAddress( shared )
	var first = std.task.run( function( ) Fill( at ) )
	var second = std.task.run( function( ) Fill( at ) )
	var third = std.task.run( function( ) Fill( at ) )
	var sum = Fill( at )
	var same = std.task.wait( first ) = sum and std.task.wait( second ) = sum and std.task.wait( third ) = sum
	std.io.dumpln( " ", "shared", Count( shared ), same, sum )
	Destroy( shared )
	return 0
endfunction

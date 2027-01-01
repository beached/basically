' EXPECT: exit 0
' OUTPUT: default 10
' OUTPUT: default 20
' OUTPUT: default 30
' OUTPUT: after 3
' OUTPUT: block 10
' OUTPUT: block 20
' OUTPUT: block 30
' OUTPUT: again 10
' OUTPUT: indexed 1
' OUTPUT: indexed 2
' OUTPUT: jumps 1
' OUTPUT: jumps 3
' OUTPUT: resumed 5
' OUTPUT: nested 1 1
' OUTPUT: nested 1 2
' OUTPUT: nested 2 1
' OUTPUT: nested 2 2
' OUTPUT: member 1
' OUTPUT: member 2
' OUTPUT: member 3
' OUTPUT: kept 3
' OUTPUT: ignored 4
' OUTPUT: generic 6 60
' OUTPUT: token 1
' OUTPUT: drop 1
' OUTPUT: token 2
' OUTPUT: drop 2
' OUTPUT: drop 1
' OUTPUT: first 1
' OUTPUT: failing 1
' OUTPUT: failing 2
' OUTPUT: caught no more
' OUTPUT: boxed a
' OUTPUT: boxed b
' OUTPUT: block gone
' OUTPUT: after box

' foreach over has_more( ) and pull( ), and over a std.Iterable block
class Count
	var n = 0
	var stop = 3

	function has_more( ) as Boolean
		return n < stop
	endfunction

	function pull( ) as Int64
		n = n + 1
		return n
	endfunction
endclass

' A type that cannot be changed, looped over by a block
class Bag
	var items = { 10, 20, 30 }
endclass

customize std.Iterable( of Bag )
	alias Item = Int64
	private var at = 0

	function has_more( from as Bag mutable ) as Boolean
		return at < from.items.size( )
	endfunction

	function pull( from as Bag mutable ) as Int64
		at = at + 1
		return from.items[at - 1]
	endfunction
endcustomize

' Says when a block's object ends, which is with its loop
class Guard
	var used = false

	function ~Guard( )
		if used then
			std.io.println( "block gone" )
		endif
	endfunction
endclass

class Box( of T )
	var items as T[]
endclass

' A generic block, whose object has a member to destroy
customize( of E ) std.Iterable( of Box( of E ) )
	alias Item = E
	private var at = 0
	private var guard = Guard( )

	function has_more( from as Box( of E ) mutable ) as Boolean
		return at < from.items.size( )
	endfunction

	function pull( from as Box( of E ) mutable ) as E
		guard.used = true
		at = at + 1
		return from.items[at - 1]
	endfunction
endcustomize

' size( ) and [] are used before has_more( ) and pull( )
class Both
	var items = { 1, 2 }

	function size( ) as Int64
		return items.size( )
	endfunction

	operator []( index as Int64 ) as Int64
		return items[index]
	endoperator

	function has_more( ) as Boolean
		return false
	endfunction

	function pull( ) as Int64
		return 99
	endfunction
endclass

declare function malloc lib "c" ( size as UInt64 ) as Handle
declare function free lib "c" ( memory as Handle )

' Cannot be copied, as it has a Handle
class Token
	var id = 0
	var alive = false
	private var memory as Handle

	unsafe function Token( number as Int64 )
		id = number
		alive = true
		memory = malloc( 8 )
	endfunction

	unsafe function ~Token( )
		if alive then
			std.io.println( "drop {}", id )
			free( memory )
		endif
	endfunction
endclass

class Tokens
	var n = 0

	function has_more( ) as Boolean
		return n < 2
	endfunction

	unsafe function pull( ) as Token
		n = n + 1
		return Token( n )
	endfunction
endclass

class Failing
	var n = 0

	function has_more( ) as Boolean
		return true
	endfunction

	function pull( ) as Int64
		n = n + 1
		if n = 3 then
			throw "no more"
		endif
		return n
	endfunction
endclass

class Holder
	var count = Count( )
endclass

function sum( of T )( group as T mutable ) as Int64
	var total = 0
	foreach x in group
		total = total + x
	next
	return total
endfunction

function make_count( stop as Int64 ) as Count
	return Count( 0, stop )
endfunction

function first_token( ) as Int64
	foreach token in Tokens( )
		return token.id
	next
	return 0
endfunction

function Main( )
	var count = Count( )
	foreach x in count
		x = x * 10
		std.io.dumpln( " ", "default", x )
	next
	std.io.dumpln( " ", "after", count.n )

	var bag = Bag( )
	foreach x in bag
		std.io.dumpln( " ", "block", x )
	next
	foreach x in bag
		std.io.dumpln( " ", "again", x )
		break
	next

	foreach x in Both( )
		std.io.dumpln( " ", "indexed", x )
	next

	var longer = Count( 0, 5 )
	foreach readonly x in longer
		if x = 2 then
			continue
		endif
		if x = 4 then
			break
		endif
		std.io.dumpln( " ", "jumps", x )
	next
	foreach x in longer
		std.io.dumpln( " ", "resumed", x )
	next

	foreach x in make_count( 2 )
		foreach y in make_count( 2 )
			std.io.dumpln( " ", "nested", x, y )
		next
	next

	var holders = { Holder( ) }
	foreach x in holders[0].count
		std.io.dumpln( " ", "member", x )
	next
	std.io.dumpln( " ", "kept", holders[0].count.n )

	var total = 0
	foreach _ in make_count( 4 )
		total = total + 1
	next
	std.io.dumpln( " ", "ignored", total )

	var generic = Count( )
	var other = Bag( )
	std.io.dumpln( " ", "generic", sum( generic ), sum( other ) )

	foreach token in Tokens( )
		std.io.dumpln( " ", "token", token.id )
	next
	std.io.dumpln( " ", "first", first_token( ) )

	try
		foreach x in Failing( )
			std.io.dumpln( " ", "failing", x )
		next
	catch( e as String )
		std.io.dumpln( " ", "caught", e )
	endtry

	var box = Box( of String )( { "a", "b" } )
	foreach text in box
		std.io.dumpln( " ", "boxed", text )
	next
	std.io.dumpln( " ", "after box" )
endfunction

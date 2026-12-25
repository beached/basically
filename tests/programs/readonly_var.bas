' EXPECT: exit 0
' READONLY VAR locals and class members cannot be mutated after initialization
' (class members may still be initialized in the class's constructors)

function AddOne( x as Int64 ) as Int64
	return x + 1
endfunction

function PushItem( arr as Int64[] mutable, v as Int64 )
	arr.append( v )
endfunction

class Counter
	private cache var hits = 0
	readonly var id as Int64
	private readonly var label = ""
	public readonly var tags as Int64[]

	function Counter( id_val as Int64, name as String )
		self.id = id_val
		label = name
		tags.append( id_val )
		PushItem( tags, id_val * 2 )
	endfunction

	function read_id( ) as Int64
		hits = hits + 1
		return id
	endfunction

	function get_label( ) as String
		return label
	endfunction

	function get_hits( ) as Int64
		return hits
	endfunction
endclass

class Boxed( of T )
	readonly var value as T

	function Boxed( v as T )
		value = v
	endfunction

	function get( ) as T
		return value
	endfunction
endclass

function Main( ) as Int32
	' Local readonly var from runtime expression
	var base = 10
	readonly var x = AddOne( base )
	if x <> 11 then
		return 1
	endif

	' Default-constructed local readonly var
	readonly var zero as Int64
	if zero <> 0 then
		return 2
	endif

	' Readonly array: reading, foreach, view, and copying to mutable var
	readonly var nums = { 10, 20, 30 }
	var sum = 0
	foreach n in nums
		sum = sum + n
	next
	if sum <> 60 or nums.size( ) <> 3 then
		return 3
	endif
	var v = nums.view( )
	if v[1] <> 20 then
		return 4
	endif
	var copy = nums
	copy[0] = 99
	if nums[0] <> 10 or copy[0] <> 99 then
		return 5
	endif

	' Readonly class object with cache var updates and non-mutating methods
	readonly var c = Counter( 7, "alpha" )
	if c.read_id( ) <> 7 or c.read_id( ) <> 7 then
		return 6
	endif
	if c.get_hits( ) <> 2 or c.get_label( ) <> "alpha" then
		return 7
	endif
	if c.tags.size( ) <> 2 or c.tags[0] <> 7 or c.tags[1] <> 14 then
		return 8
	endif

	' Mutable variable holding a class with readonly members can be reassigned as a whole
	var c2 = Counter( 1, "one" )
	c2 = Counter( 2, "two" )
	if c2.id <> 2 or c2.get_label( ) <> "two" then
		return 9
	endif

	' Generic class with readonly member
	readonly var b = Boxed( of Int64 )( 42 )
	if b.get( ) <> 42 then
		return 10
	endif

	' Lambda reading captured readonly var
	var reader = function( ) as Int64
		return x + b.value
	endfunction
	if reader( ) <> 53 then
		return 11
	endif

	' Readonly objects inside a loop (exercises invariant.start / invariant.end per iteration)
	var loop_sum = 0
	for i = 0 to 5
		readonly var item = Boxed( of Int64 )( i * 10 )
		readonly var arr = { i, i + 1 }
		loop_sum = loop_sum + item.get( ) + arr[0] + arr[1]
	next
	if loop_sum <> 125 then
		return 12
	endif

	return 0
endfunction

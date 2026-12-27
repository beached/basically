' EXPECT: exit 0
' std.swap with default move-swap, custom .swap( other ) opt-in,
' and zero-copy / move-only MutableView element swapping.

class CustomSwap
	var value = 0 as Int64
	var swaps = 0 as Int64

	function CustomSwap( )
	endfunction

	function CustomSwap( v as Int64 )
		value = v
	endfunction

	function swap( other as CustomSwap mutable )
		std.swap( value, other.value )
		swaps = swaps + 1
		other.swaps = other.swaps + 1
	endfunction
endclass

class MoveOnly
	var id = 0 as Int64
	private var tag as Handle

	function MoveOnly( )
	endfunction

	function MoveOnly( id as Int64 )
		self.id = id
	endfunction
endclass

class PairContainer
	var a = 0 as Int64
	var b = 0 as Int64

	function PairContainer( a as Int64, b as Int64 )
		self.a = a
		self.b = b
	endfunction

	function size( ) as Int64
		return 2
	endfunction

	operator []( i as Int64 ) as Int64
		if i = 0 then
			return a
		endif
		return b
	endoperator

	operator []=( i as Int64, v as Int64 )
		if i = 0 then
			a = v
		else
			b = v
		endif
	endoperator
endclass

function Main( ) as Int32
	' Basic scalars and strings
	var x = 10 as Int64
	var y = 20 as Int64
	std.swap( x, y )
	if x <> 20 or y <> 10 then
		return 1
	endif

	var s1 = "hello"
	var s2 = "world"
	std.swap( s1, s2 )
	if s1 <> "world" or s2 <> "hello" then
		return 2
	endif

	' Same-array element swap (and self-swap)
	var nums = { 1, 2, 3, 4 } as Int64[]
	std.swap( nums[0], nums[3] )
	std.swap( nums[1], nums[1] )
	if nums[0] <> 4 or nums[1] <> 2 or nums[2] <> 3 or nums[3] <> 1 then
		return 3
	endif

	' Custom .swap( other ) opt-in via std.swap, global swap, and direct method call
	var c1 = CustomSwap( 100 )
	var c2 = CustomSwap( 200 )
	std.swap( c1, c2 )
	if c1.value <> 200 or c2.value <> 100 or c1.swaps <> 1 or c2.swaps <> 1 then
		return 4
	endif
	swap( c1, c2 )
	if c1.value <> 100 or c2.value <> 200 or c1.swaps <> 2 or c2.swaps <> 2 then
		return 5
	endif
	c1.swap( c2 )
	if c1.value <> 200 or c2.value <> 100 or c1.swaps <> 3 or c2.swaps <> 3 then
		return 6
	endif

	' Custom swap through a MutableView
	var cs = { CustomSwap( 1 ), CustomSwap( 2 ), CustomSwap( 3 ) } as CustomSwap[]
	scope
		var mv = cs.mutable_view( )
		std.swap( mv[0], mv[2] )
	endscope
	if cs[0].value <> 3 or cs[2].value <> 1 or cs[0].swaps <> 1 or cs[2].swaps <> 1 then
		return 7
	endif

	' Move-only element swap through a contiguous MutableView
	var mos as MoveOnly[]
	mos.append( MoveOnly( 11 ) )
	mos.append( MoveOnly( 22 ) )
	mos.append( MoveOnly( 33 ) )
	scope
		var mv = mos.mutable_view( 1, 2 )
		std.swap( mv[0], mv[1] )
	endscope
	if mos[0].id <> 11 or mos[1].id <> 33 or mos[2].id <> 22 then
		return 8
	endif

	' Fixed array through MutableView
	var fixed = { 5, 6, 7 } as Int64[const 3]
	scope
		var mv = fixed.mutable_view( )
		std.swap( mv[0], mv[2] )
	endscope
	if fixed[0] <> 7 or fixed[1] <> 6 or fixed[2] <> 5 then
		return 9
	endif

	' User container through non-contiguous MutableView
	var pair = PairContainer( 42, 99 )
	scope
		var mv = pair.mutable_view( )
		std.swap( mv[0], mv[1] )
	endscope
	if pair.a <> 99 or pair.b <> 42 then
		return 10
	endif

	return 0
endfunction

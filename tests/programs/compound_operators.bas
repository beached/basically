' EXPECT: exit 0
' Compound assignment operators: +=, -=, *=, /=, %=, **=, <<=, >>=, &=, ^=, |=

class Vec2
	var x = 0.0
	var y = 0.0

	function Vec2( x_val as Float64, y_val as Float64 )
		x = x_val
		y = y_val
	endfunction
endclass

operator +( a as Vec2, b as Vec2 ) as Vec2
	return Vec2( a.x + b.x, a.y + b.y )
endoperator

class Bag
	var items as Int64[]

	function Bag( )
		items = { 10, 20, 30 }
	endfunction

	operator []( idx as Int64 ) as Int64
		return items[idx]
	endoperator

	operator []=( idx as Int64, value as Int64 )
		items[idx] = value
	endoperator
endclass

function Main( ) as Int32
	' Int64 arithmetic and precedence
	var a = 10
	a += 2 * 3 + 1
	if a <> 17 then
		return 1
	endif
	a -= 5
	if a <> 12 then
		return 2
	endif
	a *= 3
	if a <> 36 then
		return 3
	endif
	a /= 4
	if a <> 9 then
		return 4
	endif
	a %= 4
	if a <> 1 then
		return 5
	endif
	var p = 2
	p **= 5
	if p <> 32 then
		return 6
	endif

	' Bitwise and shift operators
	var bits = UInt32( 1 )
	bits <<= 4
	if bits <> 16 then
		return 7
	endif
	bits |= UInt32( 1 ) << 1
	if bits <> 18 then
		return 8
	endif
	bits ^= 2
	if bits <> 16 then
		return 9
	endif
	bits &= 24
	if bits <> 16 then
		return 10
	endif
	bits >>= 2
	if bits <> 4 then
		return 11
	endif

	' Smaller integer width with untyped literal
	var small = UInt8( 10 )
	small += 5
	small -= 3
	small *= 2
	if small <> 24 then
		return 12
	endif

	' Floating point
	var f = 1.5
	f += 2.25
	f *= 2.0
	f -= 1.5
	f /= 3.0
	if f <> 2.0 then
		return 13
	endif

	' String (+= String and += Char)
	var s = "hello"
	s += " world"
	s += Char( "!" )
	if s <> "hello world!" then
		return 14
	endif

	' Array elements and class members
	var arr = { 1, 2, 3 }
	arr[1] += 10
	if arr[1] <> 12 then
		return 15
	endif

	' User-defined class with operator +
	var v = Vec2( 1.0, 2.0 )
	v += Vec2( 3.0, 4.0 )
	if v.x <> 4.0 or v.y <> 6.0 then
		return 16
	endif
	v.x += 0.5
	if v.x <> 4.5 then
		return 17
	endif

	' Class with OPERATOR [] and OPERATOR []=
	var bag = Bag( )
	bag[2] += 15
	if bag[2] <> 45 then
		return 18
	endif

	return 0
endfunction

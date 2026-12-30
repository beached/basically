' EXPECT: exit 0
' OUTPUT: 8: 0 wrong
' OUTPUT: wide: 4294967294 4294967295, 1 true, 0 true
' OUTPUT: 64: 0 18446744073709551615 18446744073709551614

' Every pair of UInt8, checked against arithmetic that is wide enough
function Bytes( )
	var wrong = 0
	for i = 0 to 256
		for j = 0 to 256
			readonly var a = i as UInt8
			readonly var b = j as UInt8
			for c = 0 to 2
				readonly var carry = c = 1
				readonly var sum = a.add_carrying( b, carry )
				if sum.value as Int64 <> ( i + j + c ) % 256 or sum.carry <> ( i + j + c > 255 ) then
					wrong += 1
				endif
				readonly var less = a.sub_borrowing( b, carry )
				if less.value as Int64 <> ( i - j - c + 512 ) % 256 or less.borrow <> ( i - j - c < 0 ) then
					wrong += 1
				endif
			next
			readonly var product = a.mul_carrying( b, b, a )
			readonly var whole = i * j + j + i
			if product.value as Int64 <> whole % 256 or product.carry as Int64 <> whole / 256 then
				wrong += 1
			endif
		next
	next
	std.io.println( "8: {} wrong", wrong )
endfunction

const Sum = 5u.add_carrying( 6u, true )

function Main( )
	Bytes( )
	readonly var most = UInt32.Max
	readonly var product = most.mul_carrying( most, most, most )
	readonly var low = UInt128.Max.add_carrying( UInt128( 1 ), true )
	readonly var none = UInt128( 0 ).sub_borrowing( UInt128.Max, true )
	std.io.println( "wide: {} {}, {} {}, {} {}", product.value - 1u, product.carry, low.value, low.carry, none.value, none.borrow )
	readonly var top = UInt64.Max
	readonly var limbs = top.mul_carrying( top, 0u, 0u )
	std.io.println( "64: {} {} {}", Sum.value - 12u, top, limbs.carry )
endfunction

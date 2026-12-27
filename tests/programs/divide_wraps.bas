' EXPECT: exit 0
' FLAGS: -fwrapv
' OUTPUT: -128 0
' OUTPUT: -32768 0
' OUTPUT: -2147483648 0
' OUTPUT: -9223372036854775808 0
' OUTPUT: -170141183460469231731687303715884105728 0
' OUTPUT: -2147483648 0
' OUTPUT: -7 0 -3 1
' OUTPUT: (-2147483648, -7, -3, 4) (0, 0, 1, 0)
' The lowest value of a signed type has no positive one, so dividing it by -1
' wraps to itself with -fwrapv, as negating it does, and leaves no remainder
alias simd = std.simd

const low = -2147483648i32
const divided = low.div_wrapped( -1 )
const remainder = low.rem_wrapped( -1 )

function Show( value, by )
	std.io.println( "{} {}", value / by, value % by )
endfunction

function Main( ) as Int32
	Show( -128i8, -1i8 )
	Show( -32768i16, -1i16 )
	Show( low, -1i32 )
	Show( -9223372036854775808, -1 )
	Show( ( 1i128 ) << 127, -1i128 )
	std.io.println( "{} {}", divided, remainder )
	var seven = 7
	var by = -1
	std.io.println( "{} {} {} {}", seven / by, seven % by, seven / ( by * 2 ), seven % ( by * 2 ) )
	var values = simd.Int32x4( low, 7i32, 7i32, 8i32 )
	var divisors = simd.Int32x4( -1i32, -1i32, -2i32, 2i32 )
	std.io.println( "{} {}", values / divisors, values % divisors )
	return 0
endfunction

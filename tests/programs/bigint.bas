' EXPECT: exit 0
' OUTPUT: 0 0 0 42 -42
' OUTPUT: -9223372036854775808 9223372036854775807 18446744073709551615
' OUTPUT: -170141183460469231731687303715884105728 170141183460469231731687303715884105727
' OUTPUT: 340282366920938463463374607431768211455 -128 4294967295
' OUTPUT: 1000000000 1000000000000000007
' OUTPUT: 18446744073709551616 340282366920938463463374607431768211456
' OUTPUT: 340282366920938463463374607431768211455 -340282366920938463463374607431768211455
' OUTPUT: 16 -2
' OUTPUT: -2 16
' OUTPUT: 14 0
' OUTPUT: 0 14
' OUTPUT: 7 7
' OUTPUT: 2 -16
' OUTPUT: -16 2
' OUTPUT: 0 -14
' OUTPUT: -14 0
' OUTPUT: -7 -7
' OUTPUT: 8 8 -3 3 18446744073709551616
' OUTPUT: false true true true false false -1
' OUTPUT: false true false false true true 1
' OUTPUT: true false false true false true 0
' OUTPUT: false true true true false false -1
' OUTPUT: false true true true false false -1
' OUTPUT: true false false true false true 0
' OUTPUT: false true false false true true 1
' OUTPUT: false true true true false false -1
' OUTPUT: true false true false true false -1
' OUTPUT: 5 -1 false true 7
' OUTPUT: 0 0 false false 2
' OUTPUT: 5 1 true false 3
' OUTPUT: 222232244629420445529739893461909967206666939096499764990979600
' OUTPUT: 0 1
' OUTPUT: 18446744073709551614 18446744073709551616
import std.bigint

function Main( )
	std.io.println( "{} {} {} {} {}", std.BigInt( ), std.BigInt( 0 ), -std.BigInt( 0 ), std.BigInt( 42 ), std.BigInt( -42 ) )
	std.io.println( "{} {} {}", std.BigInt( Int64.Min ), std.BigInt( Int64.Max ), std.BigInt( UInt64.Max ) )
	std.io.println( "{} {}", std.BigInt( Int128.Min ), std.BigInt( Int128.Max ) )
	std.io.println( "{} {} {}", std.BigInt( UInt128.Max ), std.BigInt( Int8.Min ), std.BigInt( UInt32.Max ) )
	std.io.println( "{} {}", std.BigInt( 1000000000 ), std.BigInt( 1000000000000000000 ) + 7 )
	std.io.println( "{} {}", std.BigInt( UInt64.Max ) + 1, std.BigInt( UInt128.Max ) + 1 )
	std.io.println( "{} {}", std.BigInt( UInt128.Max ) + 1 - 1, 1 - ( std.BigInt( UInt128.Max ) + 1 ) )
	std.io.println( "{} {}", std.BigInt( 7 ) + std.BigInt( 9 ), std.BigInt( 7 ) - std.BigInt( 9 ) )
	std.io.println( "{} {}", std.BigInt( 7 ) + std.BigInt( -9 ), std.BigInt( 7 ) - std.BigInt( -9 ) )
	std.io.println( "{} {}", std.BigInt( 7 ) + std.BigInt( 7 ), std.BigInt( 7 ) - std.BigInt( 7 ) )
	std.io.println( "{} {}", std.BigInt( 7 ) + std.BigInt( -7 ), std.BigInt( 7 ) - std.BigInt( -7 ) )
	std.io.println( "{} {}", std.BigInt( 7 ) + std.BigInt( 0 ), std.BigInt( 7 ) - std.BigInt( 0 ) )
	std.io.println( "{} {}", std.BigInt( -7 ) + std.BigInt( 9 ), std.BigInt( -7 ) - std.BigInt( 9 ) )
	std.io.println( "{} {}", std.BigInt( -7 ) + std.BigInt( -9 ), std.BigInt( -7 ) - std.BigInt( -9 ) )
	std.io.println( "{} {}", std.BigInt( -7 ) + std.BigInt( 7 ), std.BigInt( -7 ) - std.BigInt( 7 ) )
	std.io.println( "{} {}", std.BigInt( -7 ) + std.BigInt( -7 ), std.BigInt( -7 ) - std.BigInt( -7 ) )
	std.io.println( "{} {}", std.BigInt( -7 ) + std.BigInt( 0 ), std.BigInt( -7 ) - std.BigInt( 0 ) )
	std.io.println( "{} {} {} {} {}", std.BigInt( 5 ) + 3, 3 + std.BigInt( 5 ), std.BigInt( 5 ) - 8, 8 - std.BigInt( 5 ), std.BigInt( 1 ) + UInt64.Max )
	std.io.println( "{} {} {} {} {} {} {}", ( std.BigInt( 1 ) ) = ( std.BigInt( 2 ) ), ( std.BigInt( 1 ) ) <> ( std.BigInt( 2 ) ), ( std.BigInt( 1 ) ) < ( std.BigInt( 2 ) ), ( std.BigInt( 1 ) ) <= ( std.BigInt( 2 ) ), ( std.BigInt( 1 ) ) > ( std.BigInt( 2 ) ), ( std.BigInt( 1 ) ) >= ( std.BigInt( 2 ) ), ( std.BigInt( 1 ) ) <=> ( std.BigInt( 2 ) ) )
	std.io.println( "{} {} {} {} {} {} {}", ( std.BigInt( 2 ) ) = ( std.BigInt( 1 ) ), ( std.BigInt( 2 ) ) <> ( std.BigInt( 1 ) ), ( std.BigInt( 2 ) ) < ( std.BigInt( 1 ) ), ( std.BigInt( 2 ) ) <= ( std.BigInt( 1 ) ), ( std.BigInt( 2 ) ) > ( std.BigInt( 1 ) ), ( std.BigInt( 2 ) ) >= ( std.BigInt( 1 ) ), ( std.BigInt( 2 ) ) <=> ( std.BigInt( 1 ) ) )
	std.io.println( "{} {} {} {} {} {} {}", ( std.BigInt( 2 ) ) = ( std.BigInt( 2 ) ), ( std.BigInt( 2 ) ) <> ( std.BigInt( 2 ) ), ( std.BigInt( 2 ) ) < ( std.BigInt( 2 ) ), ( std.BigInt( 2 ) ) <= ( std.BigInt( 2 ) ), ( std.BigInt( 2 ) ) > ( std.BigInt( 2 ) ), ( std.BigInt( 2 ) ) >= ( std.BigInt( 2 ) ), ( std.BigInt( 2 ) ) <=> ( std.BigInt( 2 ) ) )
	std.io.println( "{} {} {} {} {} {} {}", ( std.BigInt( -1 ) ) = ( std.BigInt( 1 ) ), ( std.BigInt( -1 ) ) <> ( std.BigInt( 1 ) ), ( std.BigInt( -1 ) ) < ( std.BigInt( 1 ) ), ( std.BigInt( -1 ) ) <= ( std.BigInt( 1 ) ), ( std.BigInt( -1 ) ) > ( std.BigInt( 1 ) ), ( std.BigInt( -1 ) ) >= ( std.BigInt( 1 ) ), ( std.BigInt( -1 ) ) <=> ( std.BigInt( 1 ) ) )
	std.io.println( "{} {} {} {} {} {} {}", ( std.BigInt( -2 ) ) = ( std.BigInt( -1 ) ), ( std.BigInt( -2 ) ) <> ( std.BigInt( -1 ) ), ( std.BigInt( -2 ) ) < ( std.BigInt( -1 ) ), ( std.BigInt( -2 ) ) <= ( std.BigInt( -1 ) ), ( std.BigInt( -2 ) ) > ( std.BigInt( -1 ) ), ( std.BigInt( -2 ) ) >= ( std.BigInt( -1 ) ), ( std.BigInt( -2 ) ) <=> ( std.BigInt( -1 ) ) )
	std.io.println( "{} {} {} {} {} {} {}", ( std.BigInt( 0 ) ) = ( std.BigInt( 0 ) ), ( std.BigInt( 0 ) ) <> ( std.BigInt( 0 ) ), ( std.BigInt( 0 ) ) < ( std.BigInt( 0 ) ), ( std.BigInt( 0 ) ) <= ( std.BigInt( 0 ) ), ( std.BigInt( 0 ) ) > ( std.BigInt( 0 ) ), ( std.BigInt( 0 ) ) >= ( std.BigInt( 0 ) ), ( std.BigInt( 0 ) ) <=> ( std.BigInt( 0 ) ) )
	std.io.println( "{} {} {} {} {} {} {}", ( std.BigInt( UInt64.Max ) + 1 ) = ( std.BigInt( UInt64.Max ) ), ( std.BigInt( UInt64.Max ) + 1 ) <> ( std.BigInt( UInt64.Max ) ), ( std.BigInt( UInt64.Max ) + 1 ) < ( std.BigInt( UInt64.Max ) ), ( std.BigInt( UInt64.Max ) + 1 ) <= ( std.BigInt( UInt64.Max ) ), ( std.BigInt( UInt64.Max ) + 1 ) > ( std.BigInt( UInt64.Max ) ), ( std.BigInt( UInt64.Max ) + 1 ) >= ( std.BigInt( UInt64.Max ) ), ( std.BigInt( UInt64.Max ) + 1 ) <=> ( std.BigInt( UInt64.Max ) ) )
	std.io.println( "{} {} {} {} {} {} {}", ( -( std.BigInt( UInt64.Max ) + 1 ) ) = ( -std.BigInt( UInt64.Max ) ), ( -( std.BigInt( UInt64.Max ) + 1 ) ) <> ( -std.BigInt( UInt64.Max ) ), ( -( std.BigInt( UInt64.Max ) + 1 ) ) < ( -std.BigInt( UInt64.Max ) ), ( -( std.BigInt( UInt64.Max ) + 1 ) ) <= ( -std.BigInt( UInt64.Max ) ), ( -( std.BigInt( UInt64.Max ) + 1 ) ) > ( -std.BigInt( UInt64.Max ) ), ( -( std.BigInt( UInt64.Max ) + 1 ) ) >= ( -std.BigInt( UInt64.Max ) ), ( -( std.BigInt( UInt64.Max ) + 1 ) ) <=> ( -std.BigInt( UInt64.Max ) ) )
	std.io.println( "{} {} {} {} {} {} {}", std.BigInt( 3 ) = 3, 3 <> std.BigInt( 3 ), std.BigInt( 3 ) < 4, 4 <= std.BigInt( 3 ), std.BigInt( -1 ) > -2, 2 >= std.BigInt( 3 ), std.BigInt( 3 ) <=> UInt8.Max )
	std.io.println( "{} {} {} {} {}", std.BigInt( -5 ).abs( ), std.BigInt( -5 ).signum( ), std.BigInt( -5 ).is_positive( ), std.BigInt( -5 ).is_negative( ), std.BigInt( -5 ).abs_diff( std.BigInt( 2 ) ) )
	std.io.println( "{} {} {} {} {}", std.BigInt( 0 ).abs( ), std.BigInt( 0 ).signum( ), std.BigInt( 0 ).is_positive( ), std.BigInt( 0 ).is_negative( ), std.BigInt( 0 ).abs_diff( std.BigInt( 2 ) ) )
	std.io.println( "{} {} {} {} {}", std.BigInt( 5 ).abs( ), std.BigInt( 5 ).signum( ), std.BigInt( 5 ).is_positive( ), std.BigInt( 5 ).is_negative( ), std.BigInt( 5 ).abs_diff( std.BigInt( 2 ) ) )
	var a = std.BigInt( 0 )
	var b = std.BigInt( 1 )
	for n = 0 to 300
		var next_one = a + b
		a = b
		b = next_one
	next
	std.io.println( "{}", a )
	for n = 0 to 300
		var before = b - a
		b = a
		a = before
	next
	std.io.println( "{} {}", a, b )
	var original = std.BigInt( UInt64.Max )
	var copy = original
	copy += 1
	original -= 1
	std.io.println( "{} {}", original, copy )
endfunction

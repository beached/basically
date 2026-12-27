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
' OUTPUT: 0 0 -1 1
' OUTPUT: 42 -42 -42 42
' OUTPUT: 340282366920938463426481119284349108225 115792089237316195423570985008687907852589419931798687112530834793049593217025
' OUTPUT: 93326215443944152681699238856266700490715968264381621468592963895217599993229915608941463976156518286253697920827223758251185210916864000000000000000000000000
' OUTPUT: 729
' OUTPUT: 1606938044258990275541962092341162602522202993782792835301376 -36472996377170786403 1 0
' OUTPUT: 125 false
' OUTPUT: true true true
' OUTPUT: 9 2 9 2
' OUTPUT: -9 2 -9 2
' OUTPUT: -9 -2 -10 3
' OUTPUT: 9 -2 10 3
' OUTPUT: -9 0 0 -3 0 -1 18446744073709551614
' OUTPUT: 4 1 -5 1
' OUTPUT: false false false false
' OUTPUT: 10
' OUTPUT: 36360291795869936842385267079543319118023385026001623040346035832580600191583895484198508262979388783308179702534403855752855931517013066142992430916562025780021771247847643450125342836565813209972590371590152578728008385990139795377610001 0
' OUTPUT: 18180145897934968421192633539771659559011692513000811520173017916290300095791947742099254131489694391654089851267201927876427965758506533071496215458281012890010885623923821725062671418282906604986295185795076289364004192995069897688805000 1
' OUTPUT: 3636029179586993684238526707954331911802338502600162304034603583258060019158389548419850826297938878330817970253440385575285593151701306614299243091656202578002177124784764345012534283656581320997259037159015257872800838 5990139795377610001
' OUTPUT: 3942190735728904904271659146704656359738140551868780248094595377334413963076725543753520777997080210963631223903408802898123793958760416034666334652242792124887950209658062295710382340478284075897958714213676720568465615 5696897239995768081
' OUTPUT: 1971095367864452452242682867353065874432169575619876921897982225914446232147550286466618614475276940208145564162587693019283192792635024191383862833732584458207349438918120705195932407265262354624888481503863288160773767 3635319398353126296
' OUTPUT: 1971095367864452458440173919395852178913962082001688031768617274349438107523104004898846324598785295143362842276731260898837962670295532659205465958983299276020409128031511850722989713254713960124540431335887651188978346 6111084050734025279
' OUTPUT: 1 3138550867693340381577612344682894744597026486837103820803
' OUTPUT: 9223372036854775808 6277101735386680763750718831477431800264181908716656787458
' OUTPUT: 36893488147419103231 170141183460469231685570443531610226691
' OUTPUT: 18446744073709551615 170141183460469231777804163900157984769
' OUTPUT: 9223372036854775807 27670116110564327425
' OUTPUT: 18446744073709551613 129127208515966861305
' OUTPUT: 128 true -5817092933824343165432524003391691164919859649719340532627567207607656859034356995566589707894210757866827613621721127496191249
' OUTPUT: 2 false true 42
' OUTPUT: 0 1 false 42
' OUTPUT: 3 2 42 3 true -12
' OUTPUT: true 0 0
' OUTPUT: true 2 false 2 -12
' OUTPUT: 100001 false true
' OUTPUT: true
' OUTPUT: -128 127 false false -128 127
' OUTPUT: -32768 32767 false false -32768 32767
' OUTPUT: -2147483648 2147483647 false false -2147483648 2147483647
' OUTPUT: -9223372036854775808 9223372036854775807 false false -9223372036854775808 9223372036854775807
' OUTPUT: -170141183460469231731687303715884105728 170141183460469231731687303715884105727 false false -170141183460469231731687303715884105728 170141183460469231731687303715884105727
' OUTPUT: 0 255 false false 0 255
' OUTPUT: 0 65535 false false 0 65535
' OUTPUT: 0 4294967295 false false 0 4294967295
' OUTPUT: 0 18446744073709551615 false false 0 18446744073709551615
' OUTPUT: 0 340282366920938463463374607431768211455 false false 0 340282366920938463463374607431768211455
' OUTPUT: false false -7
' OUTPUT: 10000000000000000000 99999999999999999999999999999999999999 -1000000000000000000000000000000000000000000000000000000000
' OUTPUT: 3 1 2 3 false
' OUTPUT: 0 0 0 0 0 0 -1
' OUTPUT: 0 3 3
' OUTPUT: 0 -3 -3
' OUTPUT: 5 10 92233720368547758080 5 2 0 -6
' OUTPUT: 1 7 6
' OUTPUT: 5 -3 -8
' OUTPUT: -5 -10 -92233720368547758080 -5 -3 -1 4
' OUTPUT: 3 -5 -8
' OUTPUT: -7 -1 6
' OUTPUT: -1 -2 -18446744073709551616 -1 -1 -1 0
' OUTPUT: 3 -1 -4
' OUTPUT: -3 -1 2
' OUTPUT: -18446744073709551616 -1 -1 -18446744073709551616 0 -340282366920938463463374607431768211455 340282366920938463463374607431768211455
' OUTPUT: 2 100 3 0
' OUTPUT: 590295810358705651714
' OUTPUT: 12 18 12 6 36
' OUTPUT: -12 18 12 6 36
' OUTPUT: -5 0 0 5 0
' OUTPUT: 0 0 0 0 0
' OUTPUT: -7 7 7 7 7
' OUTPUT: 1125899906842624 15050460856003445253967416883354036354022375424
' OUTPUT: 445 3 1 0 1
' OUTPUT: 1 154345368912201178109425541818297590387 154345368912201178109425541818297590387 401
import std.hash_map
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
		readonly var next_one = a + b
		a = b
		b = next_one
	next
	std.io.println( "{}", a )
	for n = 0 to 300
		readonly var before = b - a
		b = a
		a = before
	next
	std.io.println( "{} {}", a, b )
	var original = std.BigInt( UInt64.Max )
	var copy = original
	copy += 1
	original -= 1
	std.io.println( "{} {}", original, copy )
	std.io.println( "{} {} {} {}", std.BigInt( 0 ) * 5, std.BigInt( -5 ) * 0, std.BigInt( 1 ) * -1, -1 * std.BigInt( -1 ) )
	std.io.println( "{} {} {} {}", std.BigInt( 6 ) * std.BigInt( 7 ), std.BigInt( -6 ) * 7, 6 * std.BigInt( -7 ), std.BigInt( -6 ) * std.BigInt( -7 ) )
	std.io.println( "{} {}", std.BigInt( UInt64.Max ) * UInt64.Max, std.BigInt( UInt128.Max ) * UInt128.Max )
	var factorial = std.BigInt( 1 )
	for n = 1 to 101
		factorial *= n
	next
	std.io.println( "{}", factorial )
	var squared = std.BigInt( -3 )
	squared *= squared
	squared **= 3
	std.io.println( "{}", squared )
	std.io.println( "{} {} {} {}", std.BigInt( 2 ).pow( 200 ), std.BigInt( -3 ) ** 41, std.BigInt( 0 ).pow( 0 ), std.BigInt( 7 ) ** -1 )
	std.io.println( "{} {}", std.BigInt( 5 ).try_pow( 3 ).value( ), std.BigInt( 5 ).try_pow( -1 ).has_value( ) )
	readonly var big = std.BigInt( 3 ).pow( 4000 )
	readonly var small = std.BigInt( 7 ).pow( 900 )
	std.io.println( "{} {} {}", big * big = std.BigInt( 9 ).pow( 4000 ), big * small = small * big, ( big + 1 ) * ( big - 1 ) = big * big - 1 )
	std.io.println( "{} {} {} {}", std.BigInt( 47 ) / std.BigInt( 5 ), std.BigInt( 47 ) % std.BigInt( 5 ), std.BigInt( 47 ).div_euclid( std.BigInt( 5 ) ), std.BigInt( 47 ).rem_euclid( std.BigInt( 5 ) ) )
	std.io.println( "{} {} {} {}", std.BigInt( 47 ) / std.BigInt( -5 ), std.BigInt( 47 ) % std.BigInt( -5 ), std.BigInt( 47 ).div_euclid( std.BigInt( -5 ) ), std.BigInt( 47 ).rem_euclid( std.BigInt( -5 ) ) )
	std.io.println( "{} {} {} {}", std.BigInt( -47 ) / std.BigInt( 5 ), std.BigInt( -47 ) % std.BigInt( 5 ), std.BigInt( -47 ).div_euclid( std.BigInt( 5 ) ), std.BigInt( -47 ).rem_euclid( std.BigInt( 5 ) ) )
	std.io.println( "{} {} {} {}", std.BigInt( -47 ) / std.BigInt( -5 ), std.BigInt( -47 ) % std.BigInt( -5 ), std.BigInt( -47 ).div_euclid( std.BigInt( -5 ) ), std.BigInt( -47 ).rem_euclid( std.BigInt( -5 ) ) )
	std.io.println( "{} {} {} {} {} {} {}", std.BigInt( 45 ) / -5, -45 % std.BigInt( 5 ), std.BigInt( 3 ) / 7, std.BigInt( -3 ) % 7, std.BigInt( 0 ) / -7, std.BigInt( 7 ).div_euclid( -7 ), std.BigInt( -1 ).rem_euclid( UInt64.Max ) )
	std.io.println( "{} {} {} {}", std.BigInt( 9 ).try_div( 2 ).value( ), std.BigInt( 9 ).try_rem( 2 ).value( ), std.BigInt( -9 ).try_div_euclid( 2 ).value( ), std.BigInt( -9 ).try_rem_euclid( 2 ).value( ) )
	std.io.println( "{} {} {} {}", std.BigInt( 9 ).try_div( 0 ).has_value( ), std.BigInt( 9 ).try_rem( 0 ).has_value( ), std.BigInt( 9 ).try_div_euclid( 0 ).has_value( ), std.BigInt( 9 ).try_rem_euclid( std.BigInt( 0 ) ).has_value( ) )
	var halved = std.BigInt( 10 ).pow( 40 )
	halved /= 1000
	halved %= std.BigInt( 999999999999 )
	std.io.println( "{}", halved )
	std.io.println( "{} {}", std.BigInt( 3 ).pow( 500 ) / 1u, std.BigInt( 3 ).pow( 500 ) % 1u )
	std.io.println( "{} {}", std.BigInt( 3 ).pow( 500 ) / 2u, std.BigInt( 3 ).pow( 500 ) % 2u )
	std.io.println( "{} {}", std.BigInt( 3 ).pow( 500 ) / 10000000000000000000u, std.BigInt( 3 ).pow( 500 ) % 10000000000000000000u )
	std.io.println( "{} {}", std.BigInt( 3 ).pow( 500 ) / 9223372036854775808u, std.BigInt( 3 ).pow( 500 ) % 9223372036854775808u )
	std.io.println( "{} {}", std.BigInt( 3 ).pow( 500 ) / 18446744073709551615u, std.BigInt( 3 ).pow( 500 ) % 18446744073709551615u )
	std.io.println( "{} {}", std.BigInt( 3 ).pow( 500 ) / 18446744073709551557u, std.BigInt( 3 ).pow( 500 ) % 18446744073709551557u )
	readonly var two64 = std.BigInt( UInt64.Max ) + 1
	std.io.println( "{} {}", ( ( std.BigInt( 18446744073709551614u ) * two64 + 2u ) * two64 + 2u ) / ( ( std.BigInt( 9223372036854775807u ) * two64 + 1u ) * two64 + 9223372036854775807u ), ( ( std.BigInt( 18446744073709551614u ) * two64 + 2u ) * two64 + 2u ) % ( ( std.BigInt( 9223372036854775807u ) * two64 + 1u ) * two64 + 9223372036854775807u ) )
	std.io.println( "{} {}", ( ( ( std.BigInt( 9223372036854775808u ) * two64 + 18446744073709551615u ) * two64 + 1u ) * two64 + 2u ) / ( ( std.BigInt( 18446744073709551615u ) * two64 + 18446744073709551614u ) * two64 + 9223372036854775807u ), ( ( ( std.BigInt( 9223372036854775808u ) * two64 + 18446744073709551615u ) * two64 + 1u ) * two64 + 2u ) % ( ( std.BigInt( 18446744073709551615u ) * two64 + 18446744073709551614u ) * two64 + 9223372036854775807u ) )
	std.io.println( "{} {}", ( ( std.BigInt( 18446744073709551614u ) * two64 + 2u ) * two64 + 9223372036854775809u ) / ( std.BigInt( 9223372036854775807u ) * two64 + 2u ), ( ( std.BigInt( 18446744073709551614u ) * two64 + 2u ) * two64 + 9223372036854775809u ) % ( std.BigInt( 9223372036854775807u ) * two64 + 2u ) )
	std.io.println( "{} {}", ( ( std.BigInt( 18446744073709551614u ) * two64 + 3u ) * two64 + 2u ) / ( std.BigInt( 18446744073709551614u ) * two64 + 9223372036854775807u ), ( ( std.BigInt( 18446744073709551614u ) * two64 + 3u ) * two64 + 2u ) % ( std.BigInt( 18446744073709551614u ) * two64 + 9223372036854775807u ) )
	std.io.println( "{} {}", ( std.BigInt( 18446744073709551615u ) * two64 + 2u ) / ( std.BigInt( 1u ) * two64 + 18446744073709551615u ), ( std.BigInt( 18446744073709551615u ) * two64 + 2u ) % ( std.BigInt( 1u ) * two64 + 18446744073709551615u ) )
	std.io.println( "{} {}", ( ( std.BigInt( 9223372036854775807u ) * two64 + 9223372036854775809u ) * two64 + 18446744073709551615u ) / ( std.BigInt( 9223372036854775808u ) * two64 + 18446744073709551614u ), ( ( std.BigInt( 9223372036854775807u ) * two64 + 9223372036854775809u ) * two64 + 18446744073709551615u ) % ( std.BigInt( 9223372036854775808u ) * two64 + 18446744073709551614u ) )
	var parsed = std.BigInt( )
	readonly var all = std.numeric.from_chars( "-5817092933824343165432524003391691164919859649719340532627567207607656859034356995566589707894210757866827613621721127496191249", parsed )
	std.io.println( "{} {} {}", all.count, all.ok( ), parsed )
	parsed = std.BigInt( 42 )
	readonly var none = std.numeric.from_chars( "-x", parsed )
	readonly var plus = std.numeric.from_chars( "+5", parsed )
	std.io.println( "{} {} {} {}", plus.count + 2, none.ok( ), none.status = std.numeric.ParseResult.not_a_number, parsed )
	readonly var limited = std.numeric.from_chars( "123", parsed, 0, 2 )
	std.io.println( "{} {} {} {}", limited.count - 3, limited.status - 1, limited.ok( ), parsed )
	readonly var part = std.numeric.from_chars( "a-12b", parsed, 1 )
	std.io.println( "{} {} 42 {} {} {}", part.count, part.count - 1, part.count, part.ok( ), parsed )
	var zero = std.BigInt( 5 )
	readonly var minus_zero = std.numeric.from_chars( "-000", zero )
	std.io.println( "{} {} {}", minus_zero.ok( ), zero, zero.signum( ) )
	var units = Char8[4]
	readonly var wrote = std.numeric.to_chars( units, parsed, 1 )
	var tiny = Byte[2]
	readonly var refused = std.numeric.to_chars( tiny, parsed )
	std.io.println( "{} {} {} {} {}", wrote.ok( ), wrote.count - 1, refused.ok( ), tiny.size( ), String( units.slice( 1, 3 ) ) )
	var long = Char8[100001]
	for i = 0 to long.size( )
		long[i] = 57 as Char8
	next
	readonly var too_long = std.numeric.from_chars( long, parsed )
	readonly var allowed = std.numeric.from_chars( long, parsed, 0, 200000 )
	std.io.println( "{} {} {}", too_long.count, too_long.ok( ), allowed.ok( ) )
	std.io.println( "{}", parsed = std.BigInt( 10 ).pow( 100001 ) - 1 )
	std.io.println( "{} {} {} {} {} {}", std.BigInt( Int8.Min ) as Int8, std.BigInt( Int8.Max ) as Int8, ( std.BigInt( Int8.Min ) - 1 ).try_to( Int8 ).has_value( ), ( std.BigInt( Int8.Max ) + 1 ).try_to( Int8 ).has_value( ), std.BigInt( Int8.Min ).try_to( Int8 ).value( ), std.BigInt( Int8.Max ).try_to( Int8 ).value( ) )
	std.io.println( "{} {} {} {} {} {}", std.BigInt( Int16.Min ) as Int16, std.BigInt( Int16.Max ) as Int16, ( std.BigInt( Int16.Min ) - 1 ).try_to( Int16 ).has_value( ), ( std.BigInt( Int16.Max ) + 1 ).try_to( Int16 ).has_value( ), std.BigInt( Int16.Min ).try_to( Int16 ).value( ), std.BigInt( Int16.Max ).try_to( Int16 ).value( ) )
	std.io.println( "{} {} {} {} {} {}", std.BigInt( Int32.Min ) as Int32, std.BigInt( Int32.Max ) as Int32, ( std.BigInt( Int32.Min ) - 1 ).try_to( Int32 ).has_value( ), ( std.BigInt( Int32.Max ) + 1 ).try_to( Int32 ).has_value( ), std.BigInt( Int32.Min ).try_to( Int32 ).value( ), std.BigInt( Int32.Max ).try_to( Int32 ).value( ) )
	std.io.println( "{} {} {} {} {} {}", std.BigInt( Int64.Min ) as Int64, std.BigInt( Int64.Max ) as Int64, ( std.BigInt( Int64.Min ) - 1 ).try_to( Int64 ).has_value( ), ( std.BigInt( Int64.Max ) + 1 ).try_to( Int64 ).has_value( ), std.BigInt( Int64.Min ).try_to( Int64 ).value( ), std.BigInt( Int64.Max ).try_to( Int64 ).value( ) )
	std.io.println( "{} {} {} {} {} {}", std.BigInt( Int128.Min ) as Int128, std.BigInt( Int128.Max ) as Int128, ( std.BigInt( Int128.Min ) - 1 ).try_to( Int128 ).has_value( ), ( std.BigInt( Int128.Max ) + 1 ).try_to( Int128 ).has_value( ), std.BigInt( Int128.Min ).try_to( Int128 ).value( ), std.BigInt( Int128.Max ).try_to( Int128 ).value( ) )
	std.io.println( "{} {} {} {} {} {}", std.BigInt( UInt8.Min ) as UInt8, std.BigInt( UInt8.Max ) as UInt8, ( std.BigInt( UInt8.Min ) - 1 ).try_to( UInt8 ).has_value( ), ( std.BigInt( UInt8.Max ) + 1 ).try_to( UInt8 ).has_value( ), std.BigInt( UInt8.Min ).try_to( UInt8 ).value( ), std.BigInt( UInt8.Max ).try_to( UInt8 ).value( ) )
	std.io.println( "{} {} {} {} {} {}", std.BigInt( UInt16.Min ) as UInt16, std.BigInt( UInt16.Max ) as UInt16, ( std.BigInt( UInt16.Min ) - 1 ).try_to( UInt16 ).has_value( ), ( std.BigInt( UInt16.Max ) + 1 ).try_to( UInt16 ).has_value( ), std.BigInt( UInt16.Min ).try_to( UInt16 ).value( ), std.BigInt( UInt16.Max ).try_to( UInt16 ).value( ) )
	std.io.println( "{} {} {} {} {} {}", std.BigInt( UInt32.Min ) as UInt32, std.BigInt( UInt32.Max ) as UInt32, ( std.BigInt( UInt32.Min ) - 1 ).try_to( UInt32 ).has_value( ), ( std.BigInt( UInt32.Max ) + 1 ).try_to( UInt32 ).has_value( ), std.BigInt( UInt32.Min ).try_to( UInt32 ).value( ), std.BigInt( UInt32.Max ).try_to( UInt32 ).value( ) )
	std.io.println( "{} {} {} {} {} {}", std.BigInt( UInt64.Min ) as UInt64, std.BigInt( UInt64.Max ) as UInt64, ( std.BigInt( UInt64.Min ) - 1 ).try_to( UInt64 ).has_value( ), ( std.BigInt( UInt64.Max ) + 1 ).try_to( UInt64 ).has_value( ), std.BigInt( UInt64.Min ).try_to( UInt64 ).value( ), std.BigInt( UInt64.Max ).try_to( UInt64 ).value( ) )
	std.io.println( "{} {} {} {} {} {}", std.BigInt( UInt128.Min ) as UInt128, std.BigInt( UInt128.Max ) as UInt128, ( std.BigInt( UInt128.Min ) - 1 ).try_to( UInt128 ).has_value( ), ( std.BigInt( UInt128.Max ) + 1 ).try_to( UInt128 ).has_value( ), std.BigInt( UInt128.Min ).try_to( UInt128 ).value( ), std.BigInt( UInt128.Max ).try_to( UInt128 ).value( ) )
	std.io.println( "{} {} {}", std.BigInt( -1 ).try_to( UInt8 ).has_value( ), std.BigInt( 2 ).pow( 200 ).try_to( UInt128 ).has_value( ), std.BigInt( -7 ) as Int64 )
	std.io.println( "{} {} {}", std.BigInt( 10 ).pow( 19 ), std.BigInt( 10 ).pow( 38 ) - 1, -std.BigInt( 10 ).pow( 57 ) )
	var seen as std.HashMap( of std.BigInt, Int64 )
	seen[std.BigInt( 2 ).pow( 100 )] = 1
	seen[-std.BigInt( 2 ).pow( 100 )] = 2
	seen[std.BigInt( )] = 3
	std.io.println( "{} {} {} {} {}", seen.size( ), seen[std.BigInt( 4 ).pow( 50 )], seen[std.BigInt( 0 ) - std.BigInt( 4 ).pow( 50 )], seen[std.BigInt( 5 ) - 5], seen.contains( std.BigInt( 1 ) ) )
	std.io.println( "{} {} {} {} {} {} {}", std.BigInt( 0 ) << 0, std.BigInt( 0 ) << 1, std.BigInt( 0 ) << 64, std.BigInt( 0 ) >> 0, std.BigInt( 0 ) >> 1, std.BigInt( 0 ) >> 200, !std.BigInt( 0 ) )
	std.io.println( "{} {} {}", std.BigInt( 0 ) & 3, std.BigInt( 0 ) | std.BigInt( 3 ), 3 ^ std.BigInt( 0 ) )
	std.io.println( "{} {} {}", std.BigInt( 0 ) & -3, std.BigInt( 0 ) | std.BigInt( -3 ), -3 ^ std.BigInt( 0 ) )
	std.io.println( "{} {} {} {} {} {} {}", std.BigInt( 5 ) << 0, std.BigInt( 5 ) << 1, std.BigInt( 5 ) << 64, std.BigInt( 5 ) >> 0, std.BigInt( 5 ) >> 1, std.BigInt( 5 ) >> 200, !std.BigInt( 5 ) )
	std.io.println( "{} {} {}", std.BigInt( 5 ) & 3, std.BigInt( 5 ) | std.BigInt( 3 ), 3 ^ std.BigInt( 5 ) )
	std.io.println( "{} {} {}", std.BigInt( 5 ) & -3, std.BigInt( 5 ) | std.BigInt( -3 ), -3 ^ std.BigInt( 5 ) )
	std.io.println( "{} {} {} {} {} {} {}", std.BigInt( -5 ) << 0, std.BigInt( -5 ) << 1, std.BigInt( -5 ) << 64, std.BigInt( -5 ) >> 0, std.BigInt( -5 ) >> 1, std.BigInt( -5 ) >> 200, !std.BigInt( -5 ) )
	std.io.println( "{} {} {}", std.BigInt( -5 ) & 3, std.BigInt( -5 ) | std.BigInt( 3 ), 3 ^ std.BigInt( -5 ) )
	std.io.println( "{} {} {}", std.BigInt( -5 ) & -3, std.BigInt( -5 ) | std.BigInt( -3 ), -3 ^ std.BigInt( -5 ) )
	std.io.println( "{} {} {} {} {} {} {}", std.BigInt( -1 ) << 0, std.BigInt( -1 ) << 1, std.BigInt( -1 ) << 64, std.BigInt( -1 ) >> 0, std.BigInt( -1 ) >> 1, std.BigInt( -1 ) >> 200, !std.BigInt( -1 ) )
	std.io.println( "{} {} {}", std.BigInt( -1 ) & 3, std.BigInt( -1 ) | std.BigInt( 3 ), 3 ^ std.BigInt( -1 ) )
	std.io.println( "{} {} {}", std.BigInt( -1 ) & -3, std.BigInt( -1 ) | std.BigInt( -3 ), -3 ^ std.BigInt( -1 ) )
	std.io.println( "{} {} {} {} {} {} {}", ( -( std.BigInt( 1 ) << 128 ) ) >> 64, ( -( std.BigInt( 1 ) << 128 ) ) >> 128, ( -( std.BigInt( 1 ) << 128 ) ) >> 129, ( ( -( std.BigInt( 1 ) << 128 ) ) + 1 ) >> 64, ( -( std.BigInt( 1 ) << 128 ) ) & UInt64.Max, ( -( std.BigInt( 1 ) << 128 ) ) | 1, ( -( std.BigInt( 1 ) << 128 ) ) ^ -1 )
	std.io.println( "{} {} {} {}", ( std.BigInt( 3 ) << 100 ).count_ones( ), ( std.BigInt( 3 ) << 100 ).count_trailing_zeros( ), std.BigInt( -8 ).count_trailing_zeros( ), std.BigInt( ).count_ones( ) )
	var bits = std.BigInt( 1 )
	bits <<= 70
	bits |= 5
	bits &= -2
	bits ^= 1
	bits >>= 1
	std.io.println( "{}", bits )
	std.io.println( "{} {} {} {} {}", std.math.min( std.BigInt( 12 ), std.BigInt( 18 ) ), std.math.max( std.BigInt( 12 ), std.BigInt( 18 ) ), std.math.abs( std.BigInt( 12 ) ), std.math.gcd( std.BigInt( 12 ), std.BigInt( 18 ) ), std.math.lcm( std.BigInt( 12 ), std.BigInt( 18 ) ) )
	std.io.println( "{} {} {} {} {}", std.math.min( std.BigInt( -12 ), std.BigInt( 18 ) ), std.math.max( std.BigInt( -12 ), std.BigInt( 18 ) ), std.math.abs( std.BigInt( -12 ) ), std.math.gcd( std.BigInt( -12 ), std.BigInt( 18 ) ), std.math.lcm( std.BigInt( -12 ), std.BigInt( 18 ) ) )
	std.io.println( "{} {} {} {} {}", std.math.min( std.BigInt( 0 ), std.BigInt( -5 ) ), std.math.max( std.BigInt( 0 ), std.BigInt( -5 ) ), std.math.abs( std.BigInt( 0 ) ), std.math.gcd( std.BigInt( 0 ), std.BigInt( -5 ) ), std.math.lcm( std.BigInt( 0 ), std.BigInt( -5 ) ) )
	std.io.println( "{} {} {} {} {}", std.math.min( std.BigInt( 0 ), std.BigInt( 0 ) ), std.math.max( std.BigInt( 0 ), std.BigInt( 0 ) ), std.math.abs( std.BigInt( 0 ) ), std.math.gcd( std.BigInt( 0 ), std.BigInt( 0 ) ), std.math.lcm( std.BigInt( 0 ), std.BigInt( 0 ) ) )
	std.io.println( "{} {} {} {} {}", std.math.min( std.BigInt( 7 ), std.BigInt( -7 ) ), std.math.max( std.BigInt( 7 ), std.BigInt( -7 ) ), std.math.abs( std.BigInt( 7 ) ), std.math.gcd( std.BigInt( 7 ), std.BigInt( -7 ) ), std.math.lcm( std.BigInt( 7 ), std.BigInt( -7 ) ) )
	std.io.println( "{} {}", std.math.gcd( std.BigInt( 6 ).pow( 80 ), std.BigInt( 10 ).pow( 50 ) ), std.math.lcm( std.BigInt( 2 ).pow( 90 ), std.BigInt( 6 ).pow( 40 ) ) )
	std.io.println( "{} {} {} {} {}", std.BigInt( 4 ).pow_mod( 13, 497 ), std.BigInt( -3 ).pow_mod( 3, 10 ), std.BigInt( 5 ).pow_mod( 0, 7 ), std.BigInt( 5 ).pow_mod( 100, 1 ), std.BigInt( 0 ).pow_mod( 0, 9 ) )
	readonly var prime = std.BigInt( Int128.Max )
	std.io.println( "{} {} {} {}", std.BigInt( 3 ).pow_mod( prime - 1, prime ), std.BigInt( 3 ).pow_mod( std.BigInt( 1000 ), prime ), std.BigInt( 3 ).pow_mod( 1000, prime ), std.BigInt( 3 ).pow_mod( std.BigInt( 20 ), 1000 ) )
endfunction

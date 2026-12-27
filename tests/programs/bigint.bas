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
	var big = std.BigInt( 3 ).pow( 4000 )
	var small = std.BigInt( 7 ).pow( 900 )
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
	var two64 = std.BigInt( UInt64.Max ) + 1
	std.io.println( "{} {}", ( ( std.BigInt( 18446744073709551614u ) * two64 + 2u ) * two64 + 2u ) / ( ( std.BigInt( 9223372036854775807u ) * two64 + 1u ) * two64 + 9223372036854775807u ), ( ( std.BigInt( 18446744073709551614u ) * two64 + 2u ) * two64 + 2u ) % ( ( std.BigInt( 9223372036854775807u ) * two64 + 1u ) * two64 + 9223372036854775807u ) )
	std.io.println( "{} {}", ( ( ( std.BigInt( 9223372036854775808u ) * two64 + 18446744073709551615u ) * two64 + 1u ) * two64 + 2u ) / ( ( std.BigInt( 18446744073709551615u ) * two64 + 18446744073709551614u ) * two64 + 9223372036854775807u ), ( ( ( std.BigInt( 9223372036854775808u ) * two64 + 18446744073709551615u ) * two64 + 1u ) * two64 + 2u ) % ( ( std.BigInt( 18446744073709551615u ) * two64 + 18446744073709551614u ) * two64 + 9223372036854775807u ) )
	std.io.println( "{} {}", ( ( std.BigInt( 18446744073709551614u ) * two64 + 2u ) * two64 + 9223372036854775809u ) / ( std.BigInt( 9223372036854775807u ) * two64 + 2u ), ( ( std.BigInt( 18446744073709551614u ) * two64 + 2u ) * two64 + 9223372036854775809u ) % ( std.BigInt( 9223372036854775807u ) * two64 + 2u ) )
	std.io.println( "{} {}", ( ( std.BigInt( 18446744073709551614u ) * two64 + 3u ) * two64 + 2u ) / ( std.BigInt( 18446744073709551614u ) * two64 + 9223372036854775807u ), ( ( std.BigInt( 18446744073709551614u ) * two64 + 3u ) * two64 + 2u ) % ( std.BigInt( 18446744073709551614u ) * two64 + 9223372036854775807u ) )
	std.io.println( "{} {}", ( std.BigInt( 18446744073709551615u ) * two64 + 2u ) / ( std.BigInt( 1u ) * two64 + 18446744073709551615u ), ( std.BigInt( 18446744073709551615u ) * two64 + 2u ) % ( std.BigInt( 1u ) * two64 + 18446744073709551615u ) )
	std.io.println( "{} {}", ( ( std.BigInt( 9223372036854775807u ) * two64 + 9223372036854775809u ) * two64 + 18446744073709551615u ) / ( std.BigInt( 9223372036854775808u ) * two64 + 18446744073709551614u ), ( ( std.BigInt( 9223372036854775807u ) * two64 + 9223372036854775809u ) * two64 + 18446744073709551615u ) % ( std.BigInt( 9223372036854775808u ) * two64 + 18446744073709551614u ) )
endfunction

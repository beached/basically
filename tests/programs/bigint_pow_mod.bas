' EXPECT: exit 0
' OUTPUT: 0
' OUTPUT: 0
' OUTPUT: 0
' OUTPUT: 0
' OUTPUT: 0
' OUTPUT: 0
' OUTPUT: 6134983284565308489
' OUTPUT: 11594626739369269479
' OUTPUT: 6573721731411193704
' OUTPUT: 5374568026583330649
' OUTPUT: 1213238806470980154
' OUTPUT: 4684229205884437209
' OUTPUT: 13484120172208433739
' OUTPUT: 17285236367243341631
' OUTPUT: 444391532408403171
' OUTPUT: 14067694697333928723
' OUTPUT: 14208443156035992850
' OUTPUT: 14554840861208975908
' OUTPUT: 369039122595582750353854964
' OUTPUT: 440737761882843179973878499
' OUTPUT: 240066730851008783163132037
' OUTPUT: 618566614429650255604696122
' OUTPUT: 377892089812570332483373547
' OUTPUT: 506797941376203547344425414
' OUTPUT: 394598916167789787163538279
' OUTPUT: 0
' OUTPUT: 0
' OUTPUT: 0
' OUTPUT: 0
' OUTPUT: 0
' OUTPUT: 229680041192608935725706295
' OUTPUT: 0
' OUTPUT: 0
' OUTPUT: 0
' OUTPUT: 0
' OUTPUT: 0
' OUTPUT: 147573952589676412926
' OUTPUT: 1
' OUTPUT: 618970001195946201178963968 -618970001195946201178963968
' OUTPUT: 618969982749202539786272768 -618969982749202539786272768
' OUTPUT: 302231454902557782048769 -302231454902557782048769
' OUTPUT: 18014398241046529 -18014398241046529
' OUTPUT: 9 -9
' OUTPUT: 618969872068746343866171392 -618969872068746343866171392
' OUTPUT: 225 -225
' OUTPUT: 618969982749202539786272768 -618969982749202539786272768

import std.bigint

function Main( )
	readonly var prime = std.BigInt( 2 ).pow( 89 ) - 1

	' Odd moduli, of one limb and of several, with exponents of every window
	std.io.println( "{}", ( -std.BigInt( 3 ).pow( 1000 ) ).pow_mod( std.BigInt( 2 ).pow( 1 ) - 1, std.BigInt( 1 ) ) % prime )
	std.io.println( "{}", ( -std.BigInt( 3 ).pow( 1000 ) ).pow_mod( std.BigInt( 2 ).pow( 24 ) - 1, std.BigInt( 1 ) ) % prime )
	std.io.println( "{}", ( -std.BigInt( 3 ).pow( 1000 ) ).pow_mod( std.BigInt( 2 ).pow( 25 ) - 1, std.BigInt( 1 ) ) % prime )
	std.io.println( "{}", ( -std.BigInt( 3 ).pow( 1000 ) ).pow_mod( std.BigInt( 2 ).pow( 81 ) - 1, std.BigInt( 1 ) ) % prime )
	std.io.println( "{}", ( -std.BigInt( 3 ).pow( 1000 ) ).pow_mod( std.BigInt( 2 ).pow( 241 ) - 1, std.BigInt( 1 ) ) % prime )
	std.io.println( "{}", ( -std.BigInt( 3 ).pow( 1000 ) ).pow_mod( std.BigInt( 2 ).pow( 769 ) - 1, std.BigInt( 1 ) ) % prime )
	std.io.println( "{}", ( -std.BigInt( 3 ).pow( 1000 ) ).pow_mod( std.BigInt( 2 ).pow( 1 ) - 1, std.BigInt( UInt64.Max ) ) % prime )
	std.io.println( "{}", ( -std.BigInt( 3 ).pow( 1000 ) ).pow_mod( std.BigInt( 2 ).pow( 24 ) - 1, std.BigInt( UInt64.Max ) ) % prime )
	std.io.println( "{}", ( -std.BigInt( 3 ).pow( 1000 ) ).pow_mod( std.BigInt( 2 ).pow( 25 ) - 1, std.BigInt( UInt64.Max ) ) % prime )
	std.io.println( "{}", ( -std.BigInt( 3 ).pow( 1000 ) ).pow_mod( std.BigInt( 2 ).pow( 81 ) - 1, std.BigInt( UInt64.Max ) ) % prime )
	std.io.println( "{}", ( -std.BigInt( 3 ).pow( 1000 ) ).pow_mod( std.BigInt( 2 ).pow( 241 ) - 1, std.BigInt( UInt64.Max ) ) % prime )
	std.io.println( "{}", ( -std.BigInt( 3 ).pow( 1000 ) ).pow_mod( std.BigInt( 2 ).pow( 769 ) - 1, std.BigInt( UInt64.Max ) ) % prime )
	std.io.println( "{}", ( -std.BigInt( 3 ).pow( 1000 ) ).pow_mod( std.BigInt( 2 ).pow( 1 ) - 1, std.BigInt( 2 ).pow( 64 ) + 1 ) % prime )
	std.io.println( "{}", ( -std.BigInt( 3 ).pow( 1000 ) ).pow_mod( std.BigInt( 2 ).pow( 24 ) - 1, std.BigInt( 2 ).pow( 64 ) + 1 ) % prime )
	std.io.println( "{}", ( -std.BigInt( 3 ).pow( 1000 ) ).pow_mod( std.BigInt( 2 ).pow( 25 ) - 1, std.BigInt( 2 ).pow( 64 ) + 1 ) % prime )
	std.io.println( "{}", ( -std.BigInt( 3 ).pow( 1000 ) ).pow_mod( std.BigInt( 2 ).pow( 81 ) - 1, std.BigInt( 2 ).pow( 64 ) + 1 ) % prime )
	std.io.println( "{}", ( -std.BigInt( 3 ).pow( 1000 ) ).pow_mod( std.BigInt( 2 ).pow( 241 ) - 1, std.BigInt( 2 ).pow( 64 ) + 1 ) % prime )
	std.io.println( "{}", ( -std.BigInt( 3 ).pow( 1000 ) ).pow_mod( std.BigInt( 2 ).pow( 769 ) - 1, std.BigInt( 2 ).pow( 64 ) + 1 ) % prime )
	std.io.println( "{}", ( -std.BigInt( 3 ).pow( 1000 ) ).pow_mod( std.BigInt( 2 ).pow( 1 ) - 1, std.BigInt( 2 ).pow( 512 ) - 1 ) % prime )
	std.io.println( "{}", ( -std.BigInt( 3 ).pow( 1000 ) ).pow_mod( std.BigInt( 2 ).pow( 24 ) - 1, std.BigInt( 2 ).pow( 512 ) - 1 ) % prime )
	std.io.println( "{}", ( -std.BigInt( 3 ).pow( 1000 ) ).pow_mod( std.BigInt( 2 ).pow( 25 ) - 1, std.BigInt( 2 ).pow( 512 ) - 1 ) % prime )
	std.io.println( "{}", ( -std.BigInt( 3 ).pow( 1000 ) ).pow_mod( std.BigInt( 2 ).pow( 81 ) - 1, std.BigInt( 2 ).pow( 512 ) - 1 ) % prime )
	std.io.println( "{}", ( -std.BigInt( 3 ).pow( 1000 ) ).pow_mod( std.BigInt( 2 ).pow( 241 ) - 1, std.BigInt( 2 ).pow( 512 ) - 1 ) % prime )
	std.io.println( "{}", ( -std.BigInt( 3 ).pow( 1000 ) ).pow_mod( std.BigInt( 2 ).pow( 769 ) - 1, std.BigInt( 2 ).pow( 512 ) - 1 ) % prime )
	std.io.println( "{}", ( -std.BigInt( 3 ).pow( 1000 ) ).pow_mod( std.BigInt( 2 ).pow( 1 ) - 1, std.BigInt( 3 ).pow( 1300 ) ) % prime )
	std.io.println( "{}", ( -std.BigInt( 3 ).pow( 1000 ) ).pow_mod( std.BigInt( 2 ).pow( 24 ) - 1, std.BigInt( 3 ).pow( 1300 ) ) % prime )
	std.io.println( "{}", ( -std.BigInt( 3 ).pow( 1000 ) ).pow_mod( std.BigInt( 2 ).pow( 25 ) - 1, std.BigInt( 3 ).pow( 1300 ) ) % prime )
	std.io.println( "{}", ( -std.BigInt( 3 ).pow( 1000 ) ).pow_mod( std.BigInt( 2 ).pow( 81 ) - 1, std.BigInt( 3 ).pow( 1300 ) ) % prime )
	std.io.println( "{}", ( -std.BigInt( 3 ).pow( 1000 ) ).pow_mod( std.BigInt( 2 ).pow( 241 ) - 1, std.BigInt( 3 ).pow( 1300 ) ) % prime )
	std.io.println( "{}", ( -std.BigInt( 3 ).pow( 1000 ) ).pow_mod( std.BigInt( 2 ).pow( 769 ) - 1, std.BigInt( 3 ).pow( 1300 ) ) % prime )
	std.io.println( "{}", ( -std.BigInt( 3 ).pow( 1000 ) ).pow_mod( std.BigInt( 2 ).pow( 1 ) - 1, std.BigInt( 3 ).pow( 2600 ) ) % prime )
	std.io.println( "{}", ( -std.BigInt( 3 ).pow( 1000 ) ).pow_mod( std.BigInt( 2 ).pow( 24 ) - 1, std.BigInt( 3 ).pow( 2600 ) ) % prime )
	std.io.println( "{}", ( -std.BigInt( 3 ).pow( 1000 ) ).pow_mod( std.BigInt( 2 ).pow( 25 ) - 1, std.BigInt( 3 ).pow( 2600 ) ) % prime )
	std.io.println( "{}", ( -std.BigInt( 3 ).pow( 1000 ) ).pow_mod( std.BigInt( 2 ).pow( 81 ) - 1, std.BigInt( 3 ).pow( 2600 ) ) % prime )
	std.io.println( "{}", ( -std.BigInt( 3 ).pow( 1000 ) ).pow_mod( std.BigInt( 2 ).pow( 241 ) - 1, std.BigInt( 3 ).pow( 2600 ) ) % prime )
	std.io.println( "{}", ( -std.BigInt( 3 ).pow( 1000 ) ).pow_mod( std.BigInt( 2 ).pow( 769 ) - 1, std.BigInt( 3 ).pow( 2600 ) ) % prime )
	std.io.println( "{}", ( std.BigInt( 2 ).pow( 512 ) - 2 ).pow_mod( 65537, std.BigInt( 2 ).pow( 512 ) - 1 ) % prime )
	std.io.println( "{}", std.BigInt( 2 ).pow( 512 ).pow_mod( std.BigInt( 2 ).pow( 100 ), std.BigInt( 2 ).pow( 512 ) - 1 ) % prime )

	' Squares, which have their own multiplication, below and above Karatsuba
	scope
		readonly var x = std.BigInt( 2 ).pow( 63 ) - 1
		std.io.println( "{} {}", ( x * x ) % prime, ( x * -x ) % prime )
	endscope
	scope
		readonly var x = std.BigInt( 2 ).pow( 64 ) - 1
		std.io.println( "{} {}", ( x * x ) % prime, ( x * -x ) % prime )
	endscope
	scope
		readonly var x = std.BigInt( 2 ).pow( 128 ) - 1
		std.io.println( "{} {}", ( x * x ) % prime, ( x * -x ) % prime )
	endscope
	scope
		readonly var x = std.BigInt( 2 ).pow( 4032 ) - 1
		std.io.println( "{} {}", ( x * x ) % prime, ( x * -x ) % prime )
	endscope
	scope
		readonly var x = std.BigInt( 2 ).pow( 4096 ) - 1
		std.io.println( "{} {}", ( x * x ) % prime, ( x * -x ) % prime )
	endscope
	scope
		readonly var x = std.BigInt( 2 ).pow( 4160 ) - 1
		std.io.println( "{} {}", ( x * x ) % prime, ( x * -x ) % prime )
	endscope
	scope
		readonly var x = std.BigInt( 2 ).pow( 8192 ) - 1
		std.io.println( "{} {}", ( x * x ) % prime, ( x * -x ) % prime )
	endscope
	scope
		readonly var x = std.BigInt( 2 ).pow( 20000 ) - 1
		std.io.println( "{} {}", ( x * x ) % prime, ( x * -x ) % prime )
	endscope
endfunction

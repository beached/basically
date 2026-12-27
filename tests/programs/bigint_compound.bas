' EXPECT: exit 0
' OUTPUT: 2249098112380182300621359566087314152900417564378173735905071408085171068365913269447211001
' OUTPUT: -7842120212316666514962666841824016026232388919964728232018800740176720983317379534712059413807375799
' OUTPUT: 2249098112380182300621359566087314152900417564378173735905071408085171068365913269447211001
' OUTPUT: 0 false false
' OUTPUT: 8320987112741390144276341183223364380754172606361245952449277696409600000000000000
' OUTPUT: -8320987170988299933466072193157752663317723271640454196977999363554543874867200000000000000
' OUTPUT: -20828724844037502720297182633491862564177736235633695917194865086986809788246658967986649087664971827372674252800000000000000
' OUTPUT: 5
' OUTPUT: 45038738570194893415840490919850262209006907661963440709279963115331687532044325244884573205931513485066979635137843417108804
' OUTPUT: 90077477140389786831680981839700524418013815323926881418559926230663375064088650489769146411863026970133959270275686834217608
' OUTPUT: 0
' OUTPUT: 848893289597177988349502846021701343928831234643860559854981192
' OUTPUT: 265613988875874769338781322035779626829233452653394495974574961739092490901302182994384699044002
' OUTPUT: 796841966627624308016343966107338880487700357960183487923724885217277472703906548983154097132009
' OUTPUT: 115792089237316195423570985008687907853269984665640564039457584007913129639935
' OUTPUT: 115792089237316195423570985008687907853269984665640564039457584007913129639936
' OUTPUT: -7

import std.bigint

function Main( )
	var total = std.BigInt( 3 ).pow( 100 )
	for i = 0 to 100
		total += std.BigInt( 3 ).pow( 90 + i )
	next
	std.io.println( "{}", total )
	for i = 0 to 120
		total -= std.BigInt( 3 ).pow( 90 + i )
	next
	std.io.println( "{}", total )
	for i = 0 to 120
		total += std.BigInt( 3 ).pow( 90 + i )
	next
	std.io.println( "{}", total )
	total -= total
	std.io.println( "{} {} {}", total, total.is_positive( ), total.is_negative( ) )

	var product = std.BigInt( 1 )
	for i = 1 to 61
		product *= i
	next
	std.io.println( "{}", product )
	product *= -1000000007
	std.io.println( "{}", product )
	product *= std.BigInt( 3 ).pow( 70 )
	std.io.println( "{}", product )
	product *= 0
	product += 5
	std.io.println( "{}", product )

	var x = std.BigInt( 3 ).pow( 130 )
	x += x
	x *= x
	std.io.println( "{}", x )
	x += x
	std.io.println( "{}", x )
	x -= x
	std.io.println( "{}", x )

	var values = std.BigInt[2]
	values[0] = std.BigInt( 3 ).pow( 130 )
	var at = values.size( ) - 2
	values[at] += values[0]
	values[at] += values[0]
	values[at] += values[0]
	std.io.println( "{}", values[0] )

	var first = std.BigInt( 3 ).pow( 200 )
	first += 1
	readonly var second = first
	first += 1
	first *= 3
	std.io.println( "{}", second )
	std.io.println( "{}", first )

	var wide = std.BigInt( 2 ).pow( 256 )
	wide -= 1
	std.io.println( "{}", wide )
	wide += 1
	std.io.println( "{}", wide )
	wide -= std.BigInt( 2 ).pow( 256 )
	wide += -7
	std.io.println( "{}", wide )
endfunction

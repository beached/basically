' EXPECT: exit 0
' OUTPUT: 5 -5
' OUTPUT: TRUE TRUE TRUE TRUE
' OUTPUT: 3 TRUE TRUE
' OUTPUT: TRUE TRUE
' OUTPUT: known TRUE, known TRUE, known TRUE, running TRUE
' OUTPUT: wide
' Int128 and UInt128 values worked out while compiling keep all of their bits
function Five( ) as Int128
	return 5
endfunction

function Power( n as Int64 ) as Int128
	var result = 1 as Int128
	for i = 0 to n
		result = result * 2 as Int128
	next
	return result
endfunction

' The highest and lowest Int128, and the highest UInt128
function Highest( ) as Int128
	return Power( 126 ) - 1 as Int128 + Power( 126 )
endfunction

function Lowest( ) as Int128
	return -Highest( ) - 1 as Int128
endfunction

function AllBits( ) as UInt128
	return 0 as UInt128 - 1 as UInt128
endfunction

function Powers( ) as Int128[]
	var r as Int128[]
	r.Append( Power( 1 ) )
	r.Append( Power( 64 ) )
	r.Append( -Power( 100 ) )
	return r
endfunction

class Pair
	var low = 0 as Int128
	var high = 0 as UInt128
endclass

function MakePair( ) as Pair
	var p as Pair
	p.low = Lowest( )
	p.high = AllBits( )
	return p
endfunction

const five = Five( )
const minus = -Five( )
const highest = Highest( )
const lowest = Lowest( )
const all = AllBits( )
const two64 = Power( 64 )
const powers = Powers( )
const pair = MakePair( )

function Same( n as Int128 const, other as Int128 ) as String
	if std.refl.can_evaluate( n ) then
		return "known " + ( n = other ) as String
	endif
	return "running " + ( n = other ) as String
endfunction

function Main( args as String[] ) as Int32
	std.io.PrintLn( "{} {}", five as Int64, minus as Int64 )
	' Compared with values worked out when the program runs
	var n = args.Size( ) - 1
	std.io.PrintLn( "{} {} {} {}", highest = Power( 126 + n ) - 1 as Int128 + Power( 126 + n ), lowest = Highest( ) + Power( n ), all = AllBits( ), two64 = Power( 64 + n ) )
	std.io.PrintLn( "{} {} {}", powers.Size( ), powers[1] = Power( 64 + n ), powers[2] = -Power( 100 + n ) )
	std.io.PrintLn( "{} {}", pair.low = Lowest( ), pair.high = AllBits( ) )
	var running = Power( 90 + n )
	std.io.PrintLn( "{}, {}, {}, {}", Same( -18446744073709551616, -Power( 64 + n ) ), Same( Lowest( ), lowest ), Same( Power( 90 ), running ), Same( running, Power( 90 ) ) )
	if two64 = Int128( 18446744073709551616 ) then
		std.io.PrintLn( "wide" )
	else
		std.io.PrintLn( "not wide" )
	endif
	return 0
endfunction

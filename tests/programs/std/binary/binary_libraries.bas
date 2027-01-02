' EXPECT: exit 0
' OUTPUT: -123456789012345678901234567890
' OUTPUT: 5 true true
' OUTPUT: 1500000000 true
import std.binary
import std.binary_bigint
import std.binary_bitset
import std.binary_time
import std.bigint
import std.bitset
import std.time

function Main( ) as Int32
	var big = std.BigInt( -123456789012345678901234567890i128 )
	std.io.println( "{}", std.binary.decode( std.BigInt, std.binary.encode( big ) ) )
	var word = std.Bitset( of UInt8 )( 5u8 )
	var bits = std.DynamicBitset( 70 )
	bits[69] = true
	var copy = std.binary.decode( std.DynamicBitset, std.binary.encode( bits ) )
	std.io.println( "{} {} {}", std.binary.decode( std.Bitset( of UInt8 ), std.binary.encode( word ) ).bits( ), copy.size( ) = 70, copy[69] )
	var length = std.time.milliseconds( 1500 )
	var now = std.time.now( )
	var length_copy = std.binary.decode( std.refl.typeof( length ), std.binary.encode( length ) )
	var now_copy = std.binary.decode( std.refl.typeof( now ), std.binary.encode( now ) )
	std.io.println( "{} {}", length_copy.count( ), now_copy = now )
	return 0
endfunction

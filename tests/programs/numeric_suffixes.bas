' EXPECT: exit 0
enum Small as Int8
	low = -128i8
	high = 127i8
endenum

const limit = 5i32
const doubled = limit * 2
const mask = &HFFu8

function show( x ) as String
	return std.refl.typename( x ) + " " + ( x as String )
endfunction

function which( _ as Int32 ) as String
	return "Int32"
endfunction

function which( _ as Int64 ) as String
	return "Int64"
endfunction

function count( ...args ) as Int64
	foreach a in args
		std.io.println( "{}", show( a ) )
	next
	return 0
endfunction

function Main( _ as String[] ) as Int32
	std.io.println( "{} {} {}", show( 127i8 ), show( 32767i16 ), show( 2147483647i32 ) )
	std.io.println( "{} {}", show( 9223372036854775807i64 ), show( 170141183460469231731687303715884105727i128 ) )
	std.io.println( "{} {} {}", show( 255u8 ), show( 65535u16 ), show( 4294967295u32 ) )
	std.io.println( "{} {}", show( 18446744073709551615u64 ), show( 340282366920938463463374607431768211455u128 ) )
	std.io.println( "{} {} {}", show( -128i8 ), show( -32768i16 ), show( -2147483648i32 ) )
	std.io.println( "{} {}", show( -9223372036854775808i64 ), show( -170141183460469231731687303715884105728i128 ) )
	std.io.println( "{} {} {}", show( 0.1fp32 ), show( 10fp32 ), show( -1.5e3fp64 ) )
	std.io.println( "{} {} {}", show( &H7FI8 ), show( &b1010U16 ), show( 1_000_000I32 ) )
	std.io.println( "{} {}", show( 2.5FP32 ), show( 7U ) )
	std.io.println( "{} {}", which( 1i32 ), which( 1i64 ) )
	var wide = 0i64
	wide = 5i32
	var sum = 100i16 + 5i8
	var other = 3 * 4i16
	std.io.println( "{} {} {}", show( wide ), show( sum ), show( other ) )
	std.io.println( "{} {} {}", show( limit ), show( doubled ), show( mask ) )
	std.io.println( "{} {}", Small.low as Int8, Small.high as Int8 )
	return count( 1i8, 2u64, 3.0fp32 ) as Int32
endfunction

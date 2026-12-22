' EXPECT: exit 0
' OUTPUT: 3 1 -3 -1
' OUTPUT: 5.0 1.0 -2.0
' OUTPUT: 5.0 1.0 -2.0
' OUTPUT: 7 14 21 3.5 49
' OUTPUT: 4 4.5 12.0 20.5
' OUTPUT: 250 251 252 2525352
' OUTPUT: 1.5 3.0 4.5 18.0
' LAYOUT C classes passed and given by value, as C structs, in each way the C
' rules have: in integer registers, in float registers, both, and in memory
class DivResult layout c
	var quotient as Int32
	var remainder as Int32
endclass

class LongDivResult layout c
	var quotient as Int64
	var remainder as Int64
endclass

class Complex layout c
	var real as Float64
	var imaginary as Float64
endclass

class Complex32 layout c
	var real as Float32
	var imaginary as Float32
endclass

class Big layout c
	var a as Int64
	var b as Int64
	var c as Int64
	var d as Float64
endclass

class Mixed layout c
	var i as Int32
	var f as Float32
	var d as Float64
endclass

class Small3 layout c
	var a as UInt8
	var b as UInt8
	var c as UInt8
endclass

class Floats3 layout c
	var a as Float32
	var b as Float32
	var c as Float32
endclass

declare function div lib "c" ( numerator as Int32, denominator as Int32 ) as DivResult
declare function ldiv lib "c" ( numerator as Int64, denominator as Int64 ) as LongDivResult
declare function cabs lib "m" ( z as Complex byvalue ) as Float64
declare function conj lib "m" ( z as Complex byvalue ) as Complex
declare function cabsf lib "m" ( z as Complex32 byvalue ) as Float32
declare function conjf lib "m" ( z as Complex32 byvalue ) as Complex32
declare function make_big lib "basically_test_abi" ( a as Int64 ) as Big
declare function sum_big lib "basically_test_abi" ( value as Big byvalue ) as Int64
declare function make_mixed lib "basically_test_abi" ( i as Int32 ) as Mixed
declare function sum_mixed lib "basically_test_abi" ( value as Mixed byvalue ) as Float64
declare function make_small3 lib "basically_test_abi" ( a as UInt8 ) as Small3
declare function sum_small3 lib "basically_test_abi" ( value as Small3 byvalue ) as Int32
declare function make_floats3 lib "basically_test_abi" ( a as Float32 ) as Floats3
declare function sum_floats3 lib "basically_test_abi" ( value as Floats3 byvalue, scale as Int32 ) as Float32

unsafe function Main( args as String[] ) as Int32
	var d = div( 7, 2 )
	var l = ldiv( -7, 2 )
	std.io.println( d.quotient as String + " " + d.remainder as String + " " + l.quotient as String + " " + l.remainder as String )
	var z as Complex
	z.real = 3.0
	z.imaginary = 4.0
	var w = z
	w.real = 1.0
	w.imaginary = 2.0
	var c = conj( w )
	std.io.println( cabs( z ) as String + " " + c.real as String + " " + c.imaginary as String )
	var z32 as Complex32
	z32.real = 3.0
	z32.imaginary = 4.0
	var w32 as Complex32
	w32.real = 1.0
	w32.imaginary = 2.0
	var c32 = conjf( w32 )
	std.io.println( cabsf( z32 ) as String + " " + c32.real as String + " " + c32.imaginary as String )
	var big = make_big( 7 )
	std.io.println( big.a as String + " " + big.b as String + " " + big.c as String + " " + big.d as String + " " + sum_big( big ) as String )
	var mixed = make_mixed( 4 )
	std.io.println( mixed.i as String + " " + mixed.f as String + " " + mixed.d as String + " " + sum_mixed( mixed ) as String )
	var small = make_small3( 250 )
	std.io.println( small.a as String + " " + small.b as String + " " + small.c as String + " " + sum_small3( small ) as String )
	var floats = make_floats3( 1.5 )
	std.io.println( floats.a as String + " " + floats.b as String + " " + floats.c as String + " " + sum_floats3( floats, 2 ) as String )
	return 0
endfunction

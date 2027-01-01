' EXPECT: exit 0
' OUTPUT: array 15 right
' OUTPUT: members 15 right
' Numbers with many digits, on both sides of what the SIMD reader's short way
' takes, are the same as the compiler reads them
import std.json

class V
	var v = 0.0
endclass

function Main( )
	const want = {
		0.6394267984578837, 0.025010755222666936, -0.27502931836911926, 0.1234567890123456789, 0.0000000000000000001, -0.9999999999999999999, 0.00000000000000000001, 9.999999999999999999, 1.2345678901234567890, 99.99999999999999999, 12345678.90123456789, -9007199254740993.00, 9007199254740993.0, 0.30000000000000004, -0.0000000000000000000
	} as Float64[const 15]
	var text = "[0.6394267984578837,0.025010755222666936,-0.27502931836911926,0.1234567890123456789,0.0000000000000000001,-0.9999999999999999999,0.00000000000000000001,9.999999999999999999,1.2345678901234567890,99.99999999999999999,12345678.90123456789,-9007199254740993.00,9007199254740993.0,0.30000000000000004,-0.0000000000000000000]"
	var bytes = std.as_bytes( text )
	var right = 0
	var n = 0
	foreach x in std.json.Elements( of Float64 )( bytes )
		if std.bit_cast( UInt64, x ) = std.bit_cast( UInt64, want[n] ) then
			right = right + 1
		endif
		n = n + 1
	next
	std.io.println( "array {} right", right )
	var objects = "[{\"v\": 0.6394267984578837},{\"v\": 0.025010755222666936},{\"v\": -0.27502931836911926},{\"v\": 0.1234567890123456789},{\"v\": 0.0000000000000000001},{\"v\": -0.9999999999999999999},{\"v\": 0.00000000000000000001},{\"v\": 9.999999999999999999},{\"v\": 1.2345678901234567890},{\"v\": 99.99999999999999999},{\"v\": 12345678.90123456789},{\"v\": -9007199254740993.00},{\"v\": 9007199254740993.0},{\"v\": 0.30000000000000004},{\"v\": -0.0000000000000000000}]"
	var object_bytes = std.as_bytes( objects )
	right = 0
	n = 0
	foreach o in std.json.Elements( of V )( object_bytes )
		if std.bit_cast( UInt64, o.v ) = std.bit_cast( UInt64, want[n] ) then
			right = right + 1
		endif
		n = n + 1
	next
	std.io.println( "members {} right", right )
endfunction

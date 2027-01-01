' EXPECT: exit 0
' OUTPUT: {"a":"NaN","b":["Infinity","-Infinity",1.5],"c":1234.5}
' OUTPUT: true
' OUTPUT: {"sci":1.2345e+03,"dec":1000000000000000000000,"places":3.142,"both":"2.50"}
' OUTPUT: {"plain":-0,"zero":0,"point":-0.0,"places":-0.00,"positive":0}
' OUTPUT: {"maybe":[5,7],"big":12} 12
' OUTPUT: true true
' OUTPUT: not written
' OUTPUT: not written
' OUTPUT: 5 unexpected_token
' OUTPUT: 5 unexpected_token
' OUTPUT: 5 unexpected_token
' The options of numbers
import std.json

class Floats
	@std.json.allow_non_finite var a = 0.0
	@std.json.allow_infinity var b as Float64[]
	@std.json.allow_nan
	@std.json.number_or_quoted
	var c = 0.0
endclass

class Formats
	@std.json.scientific var sci = 1234.5
	@std.json.decimal var dec = 1.0e21
	@std.json.decimal( 3 ) var places = 3.14159
	@std.json.quoted
	@std.json.decimal( 2 )
	var both = 2.5
endclass

class Zeros
	var plain = -0.0
	@std.json.negative_zero_as_zero var zero = -0.0
	@std.json.negative_zero_as_real var point = -0.0
	@std.json.negative_zero_as_real
	@std.json.decimal( 2 )
	var places = -0.0
	@std.json.negative_zero_as_zero var positive = 0.0
endclass

class Maybe
	@std.json.number_or_quoted var maybe as Int64[]
	@std.json.number_or_quoted var big = 0
endclass

class Plain
	var x = 0.0
endclass

class NanOnly
	@std.json.allow_nan var x = 0.0
endclass

function check( T as Type const, readonly text )
	try
		_ = std.json.from_json( T, text )
		std.io.println( "read" )
	catch( e as std.json.ParseError )
		std.io.println( "{} {}", e.offset, e.reason )
	endtry
endfunction

function refuses( readonly value )
	try
		std.io.println( std.json.to_json( value ) )
	catch( e as std.json.Error )
		_ = e
		std.io.println( "not written" )
	endtry
endfunction

function Main( ) as Int32
	var floats = std.json.from_json( Floats, "{\"a\":\"NaN\",\"b\":[\"Inf\",\"-Infinity\",1.5],\"c\":\"1234.5\"}" )
	var text = std.json.to_json( floats )
	std.io.println( text )
	std.io.println( "{}", std.json.to_json( std.json.from_json( Floats, text ) ) = text )

	var formats as Formats
	std.io.println( std.json.to_json( formats ) )

	var zeros as Zeros
	var written = std.json.to_json( zeros )
	std.io.println( written )

	var maybe = std.json.from_json( Maybe, "{\"maybe\":[5,\"7\"],\"big\":\"12\"}" )
	std.io.println( "{} {}", std.json.to_json( maybe ), maybe.big )
	var back = std.json.from_json( Zeros, written )
	std.io.println( "{} {}", back.point = 0.0, std.json.to_json( back ) = written )

	var only = NanOnly( )
	var zero = 0.0
	only.x = 1.0 / zero
	refuses( only )
	var plain = Plain( )
	plain.x = zero / zero
	refuses( plain )

	check( Plain, "{\"x\":\"NaN\"}" )
	check( NanOnly, "{\"x\":\"Infinity\"}" )
	check( Plain, "{\"x\":\"1\"}" )
	return 0
endfunction

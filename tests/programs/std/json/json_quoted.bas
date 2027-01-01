' EXPECT: exit 0
' OUTPUT: {"id":"9223372036854775807","ratio":"1.5","list":["1","-2"],"maybe":"3","map":{"a":"4"},"plain":5,"big":"123456789012345678901234567890","bigs":["-7"],"number":8}
' OUTPUT: true
' OUTPUT: 6 unexpected_token
' OUTPUT: 6 invalid_number
' OUTPUT: 6 invalid_number
' OUTPUT: 6 invalid_number
' OUTPUT: 6 number_out_of_range
' OUTPUT: 7 invalid_number
' OUTPUT: 7 invalid_number
' Numbers and std.BigInt written in quotes
import std.bigint
import std.hash_map
import std.json
import std.json_bigint

class Ids
	@std.json.quoted var id = 0
	@std.json.quoted var ratio = 0.0
	@std.json.quoted var list as Int64[]
	@std.json.quoted var maybe as Optional( of Int32 )
	@std.json.quoted var map as std.HashMap( of String, UInt8 )
	var plain = 0
	@std.json.quoted var big as std.BigInt
	@std.json.quoted var bigs as std.BigInt[]
	var number as std.BigInt
endclass

class Small
	@std.json.quoted var a as Int8
endclass

class Large
	@std.json.quoted var a as std.BigInt
endclass

function check( T as Type const, readonly text )
	try
		_ = std.json.from_json( T, text )
		std.io.println( "read" )
	catch( e as std.json.ParseError )
		std.io.println( "{} {}", e.offset, e.reason )
	endtry
endfunction

function Main( ) as Int32
	var text = "{\"id\":\"9223372036854775807\",\"ratio\":\"1.5\",\"list\":[\"1\",\"-2\"],\"maybe\":\"3\",\"map\":{\"a\":\"4\"},\"plain\":5,\"big\":\"123456789012345678901234567890\",\"bigs\":[\"-7\"],\"number\":8}"
	var ids = std.json.from_json( Ids, text )
	var written = std.json.to_json( ids )
	std.io.println( written )
	std.io.println( written = text )

	check( Small, "{ \"a\":1}" )
	check( Small, "{ \"a\":\"\"}" )
	check( Small, "{ \"a\":\" 1\"}" )
	check( Small, "{ \"a\":\"01\"}" )
	check( Small, "{ \"a\":\"300\"}" )
	check( Large, "{  \"a\":\"1.5\"}" )
	check( Large, "{  \"a\":\"x\"}" )
	return 0
endfunction

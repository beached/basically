' EXPECT: exit 0
' OUTPUT: 123456789012345678901234567890123456789012345678901234567890
' OUTPUT: {"big":-99999999999999999999999999999999999999999,"list":[0,1],"maybe":340282366920938463463374607431768211456}
' OUTPUT: true
' OUTPUT: 0 invalid_number
' OUTPUT: 1 unexpected_token
' OUTPUT: 0 unexpected_token
' OUTPUT: 1 unexpected_end
' std.BigInt as a JSON number
import std.bigint
import std.json
import std.json_bigint

class Totals
	var big as std.BigInt
	var list as std.BigInt[]
	var maybe as Optional( of std.BigInt )
endclass

function check( readonly text )
	try
		_ = std.json.from_json( std.BigInt, text )
		std.io.println( "read" )
	catch( e as std.json.ParseError )
		std.io.println( "{} {}", e.offset, e.reason )
	endtry
endfunction

function Main( ) as Int32
	var digits = "123456789012345678901234567890123456789012345678901234567890"
	var big = std.json.from_json( std.BigInt, digits )
	std.io.println( std.json.to_json( big ) )

	var text = "{\"big\":-99999999999999999999999999999999999999999,\"list\":[0,1],\"maybe\":340282366920938463463374607431768211456}"
	var totals = std.json.from_json( Totals, text )
	std.io.println( std.json.to_json( totals ) )
	std.io.println( std.json.to_json( totals ) = text )

	check( "1.5" )
	check( "01" )
	check( "\"1\"" )
	check( "-" )
	return 0
endfunction

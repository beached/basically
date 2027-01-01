' EXPECT: exit 0
' OUTPUT: {"text":"00000101","list":[true,false,true,false,false,false,false,false],"number":5,"long":"110","flags":[[false,true]]}
' OUTPUT: true
' OUTPUT: 6 wrong_size
' OUTPUT: 6 invalid_bits
' OUTPUT: 5 number_out_of_range
' Bit sets have the layout that is asked for
import std.bitset
import std.json
import std.json_bitset

alias Small = std.Bitset( of UInt8 )

class Holder
	@std.json.bit_string var text as Small
	@std.json.bit_array var list as Small
	@std.json.bit_number var number as Small
	@std.json.bit_string var long as std.DynamicBitset
	@std.json.bit_array var flags as std.DynamicBitset[]
endclass

class Text
	@std.json.bit_string var a as Small
endclass

class Number
	@std.json.bit_number var a as Small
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
	var text = "{\"text\":\"00000101\",\"list\":[true,false,true,false,false,false,false,false],\"number\":5,\"long\":\"110\",\"flags\":[[false,true]]}"
	var holder = std.json.from_json( Holder, text )
	var written = std.json.to_json( holder )
	std.io.println( written )
	std.io.println( "{}", written = text )
	check( Text, "{\"a\": \"101\"}" )
	check( Text, "{\"a\": \"0000010x\"}" )
	check( Number, "{\"a\":300}" )
	return 0
endfunction

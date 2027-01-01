' EXPECT: exit 0
' OUTPUT: 0 unexpected_end
' OUTPUT: 2 unexpected_token
' OUTPUT: 3 unexpected_token
' OUTPUT: 3 unexpected_token
' OUTPUT: 2 unexpected_token
' OUTPUT: 0 unexpected_token
' OUTPUT: 0 number_out_of_range
' OUTPUT: 1 unexpected_token
' OUTPUT: 0 invalid_number
' OUTPUT: 2 unexpected_end
' OUTPUT: 1 invalid_number
' OUTPUT: 0 unexpected_token
' OUTPUT: 3 unexpected_token
' OUTPUT: 4 invalid_string
' OUTPUT: 2 unexpected_end
' OUTPUT: 4 invalid_string
' OUTPUT: 7 invalid_string
' OUTPUT: 7 invalid_string
' OUTPUT: 5 invalid_string
' OUTPUT: 0 number_out_of_range
' OUTPUT: 0 invalid_number
' OUTPUT: 0 number_out_of_range
' OUTPUT: 2 unexpected_end
' OUTPUT: 3 unexpected_end
' OUTPUT: 1 invalid_number
' OUTPUT: 1 invalid_number
' OUTPUT: 1 unexpected_token
' OUTPUT: 1 unexpected_token
' OUTPUT: 1 invalid_string
' OUTPUT: Expected a digit, at byte 2
' What is not JSON, or not the type asked for, throws a std.json.ParseError
import std.json

function check( T as Type const, readonly text )
	try
		_ = std.json.from_json( T, text )
		std.io.println( "read {}", std.refl.typename( T ) )
	catch( e as std.json.ParseError )
		std.io.println( "{} {}", e.offset, e.reason )
	endtry
endfunction

function Main( ) as Int32
	check( Int64, "" )
	check( Int64, "1 2" )
	check( Int64[], "[1 2]" )
	check( Int64[], "[1,]" )
	check( Int64[], "[1}" )
	check( Int64[], "1" )
	check( Int8, "300" )
	check( Int64, "01" )
	check( Int64, "1.5" )
	check( Float64, "1." )
	check( Float64, "-x" )
	check( Float64, "NaN" )
	check( Boolean, "tru" + "x" )
	check( String, "\"abc\n\"" )
	check( String, "\"a" )
	check( String, "\"a\\q\"" )
	check( String, "\"\\udc00\"" )
	check( String, "\"\\ud800x\"" )
	check( String, "\"\\u00g0\"" )
	check( UInt64, "-1" )
	check( Int64, "1e3" )
	check( Float64, "1e999" )
	check( Float64, "1e" )
	check( Float64, "1e+" )
	check( Float64, "-.5" )
	check( Float64, "-inf" )
	check( Float64, "00.5" )
	check( Int8, "0300" )
	' A byte that is in no UTF-8
	var bytes = "\"x\"" as Byte[]
	var bad = 255 as UInt8
	bytes[1] = bad as Byte
	check( String, bytes )
	try
		_ = std.json.from_json( Float64, "1.e5" )
	catch( e as std.json.ParseError )
		std.io.println( e as String )
	endtry
	return 0
endfunction

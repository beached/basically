' EXPECT: exit 0
' OUTPUT: 42 -7 2.5 100.0 true hi
' OUTPUT: {{1, 2}, {}, {3}}
' OUTPUT: 3
' OUTPUT: a"b\c/d é € 😀
' OUTPUT: 18446744073709551615 -170141183460469231731687303715884105728
' OUTPUT: 3 true false true
' OUTPUT: {1, 2}
' OUTPUT: 6
' OUTPUT: {0.5, -0.0, 100.0, 0.001, 0.1, 1.2345678901234567, 0.0}
' OUTPUT: {0, 0, 10}
import std.json

function Main( ) as Int32
	std.io.println( "{} {} {} {} {} {}", std.json.from_json( Int64, "42" ), std.json.from_json( Int32, " -7 " ), std.json.from_json( Float64, "2.5" ), std.json.from_json( Float32, "1e2" ), std.json.from_json( Boolean, "true" ), std.json.from_json( String, "\"hi\"" ) )
	std.io.println( std.json.from_json( Int64[][], "[ [1,2], [] ,\n\t[3] ]" ) )
	std.io.println( std.json.from_json( String[], "[\"a\",\"b\",\"\"]" ).size( ) )
	std.io.println( std.json.from_json( String, "\"a\\\"b\\\\c\\/d \\u00e9 \\u20AC \\ud83d\\ude00\"" ) )
	std.io.println( "{} {}", std.json.from_json( UInt64, "18446744073709551615" ), std.json.from_json( Int128, "-170141183460469231731687303715884105728" ) )

	var values = std.json.from_json( Optional( of Int64 )[], "[1,null,3]" )
	std.io.println( "{} {} {} {}", values.size( ), values[0].has_value( ), values[1].has_value( ), values[2].has_value( ) )

	var text = "[1,2]"
	std.io.println( std.json.from_json( Int64[], text as Byte[] ) )

	' By hand
	var reader = std.json.Reader( std.as_bytes( text ) )
	var total = 0
	reader.begin_array( )
	while reader.has_element( )
		total = total + reader.read_number( Int64 ) * 2
	wend
	reader.finish( )
	std.io.println( total )

	' Spellings that are converted as they are read, the last two beside a 0
	std.io.println( std.json.from_json( Float64[], "[0.5,-0,1E+2,1e-3,0.1000000000000000000000001,1.2345678901234567,0e0]" ) )
	std.io.println( std.json.from_json( Int64[], "[0,-0,10]" ) )
	return 0
endfunction

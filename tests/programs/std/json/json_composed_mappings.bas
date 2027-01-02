' EXPECT: exit 0
' OUTPUT: {"elements":[1,null,3],"flags":[true,false],"after":5}
' OUTPUT: "b" b
' OUTPUT: [[1],[2,3]]
' OUTPUT: ["x"]
' OUTPUT: 4 5
' OUTPUT: wrong_size
' OUTPUT: wrong_size
' Reading with std.json.array, nullable, signed, string and boolean, on a
' member and at the call, and with a mapping of its own on a block, whose
' parse takes only the type and the reader
import std.json

const maybes = std.json.array( std.json.nullable( std.json.signed ) )
const texts = std.json.array( std.json.string )

class Example
	@maybes var elements as Optional( of Int64 )[]
	@std.json.array( std.json.boolean ) var flags as Boolean[]
	var after = 0
endclass

class Name
	var text = ""
endclass

' A mapping of the program's own that needs nothing for what is inside
class AsText
	function write( of O )( out as O mutable, readonly value as Name )
		out.write_string( value.text )
	endfunction

	function parse( of R )( _ as Type const, reader as R mutable ) as Name
		var result as Name
		result.text = reader.read_string( )
		return result
	endfunction
endclass

const as_text = AsText( )

@as_text
customize std.json.Mapping( of Name )
endcustomize

function Main( ) as Int32
	var text = "{\"after\":5,\"elements\":[1,null,3],\"flags\":[true,false]}"
	std.io.println( std.json.to_json( std.json.from_json( Example, text ) ) )

	var name = std.json.from_json( Name, "\"b\"" )
	std.io.println( "{} {}", std.json.to_json( name ), name.text )

	var grid = std.json.from_json( Int64[][], "[[1],[2,3]]", std.json.array( std.json.array( std.json.signed ) ) )
	std.io.println( std.json.to_json( grid ) )
	std.io.println( std.json.to_json( std.json.from_json( String[], "[\"x\"]", texts ) ) )

	var two = std.json.from_json( Int64[const 2], "[4,5]", std.json.array( std.json.signed ) )
	std.io.println( "{} {}", two[0], two[1] )
	foreach bad in { "[1]", "[1,2,3]" }
		try
			_ = std.json.from_json( Int64[const 2], bad, std.json.array( std.json.signed ) )
		catch( e as std.json.ParseError )
			std.io.println( "{}", e.reason )
		endtry
	next
	return 0
endfunction

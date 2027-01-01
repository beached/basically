' EXPECT: exit 0
' OUTPUT: 6 6 6
' OUTPUT: 2 9
' OUTPUT: ada ada
' OUTPUT: 15
' from_json reads a View or MutableView of bytes, as a part of a larger buffer,
' and Char8[]
import std.json

class User
	var name = ""
endclass

function Sum( values as Int64[] ) as Int64
	var total = 0
	foreach value in values
		total += value
	next
	return total
endfunction

function Main( ) as Int32
	readonly var text = "[1,2,3][4,5]{\"name\":\"ada\"}"
	var units = text.code_units( )
	var bytes = std.as_bytes( units )
	readonly var whole = "[1,2,3]"
	var owned = whole.code_units( )

	var from_view = std.json.from_json( Int64[], bytes.view( 0, 7 ) )
	var from_units = std.json.from_json( Int64[], owned )
	var from_text = std.json.from_json( Int64[], whole )
	std.io.println( "{} {} {}", Sum( from_view ), Sum( from_units ), Sum( from_text ) )

	var middle = std.json.from_json( Int64[], bytes.view( 7, 5 ) )
	std.io.println( "{} {}", middle.size( ), Sum( middle ) )

	var user = std.json.from_json( User, bytes.view( 12, bytes.size( ) - 12 ) )
	var again = std.json.from_json( User, std.as_bytes( units ).view( 12, 14 ) )
	std.io.println( "{} {}", user.name, again.name )

	var buffer as Byte[]
	foreach unit in bytes
		buffer.append( unit )
	next
	scope
		var writable = buffer.mutable_view( 7, 5 )
		writable[1] = "9".code_units( )[0] as Byte
		std.io.println( Sum( std.json.from_json( Int64[], writable ) ) + 1 )
	endscope
	return 0
endfunction

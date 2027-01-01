' EXPECT: exit 0
' OUTPUT: a 2 2
' OUTPUT: b 3 0
' OUTPUT: total 5
' OUTPUT: true true
' OUTPUT: pulled 123 456
' OUTPUT: true
' OUTPUT: pulled 789
' OUTPUT: false
' OUTPUT: row 2
' OUTPUT: row 0
' OUTPUT: row 1
' OUTPUT: word a,b
' OUTPUT: word [c]
' OUTPUT: at path 7
' OUTPUT: at path 8
' OUTPUT: read 0
' OUTPUT: read 0
' OUTPUT: read 1
' OUTPUT: unexpected_token after 0
' OUTPUT: unexpected_token after 0
' OUTPUT: unexpected_token after 1
' OUTPUT: unexpected_token after 2
' OUTPUT: unexpected_token after 2
' OUTPUT: unexpected_token after 0
' OUTPUT: unexpected_end after 1
' OUTPUT: unexpected_end after 1
' OUTPUT: unexpected_end after 0
' OUTPUT: unexpected_token after 0
' OUTPUT: unexpected_end after 0
' OUTPUT: before break 1
' OUTPUT: missing_member
' OUTPUT: owner 4
' OUTPUT: owner 5
' OUTPUT: mapped 9
' OUTPUT: mapped 10
' OUTPUT: total 20001

' std.json.Elements, which parses the elements of an array one at a time
import std.json

declare function getpid lib "c" ( ) as Int32
declare function delete_file lib "c" alias "unlink" ( path as std.CString ) as Int32

' Cannot be copied, as it has a Handle
class Owner
	var id = 0
	private var memory as Handle

	function Owner( number as Int64 )
		id = number
	endfunction
endclass

customize std.json.Mapping( of Owner )
	member id

	function construct( id as Int64 ) as Owner
		return Owner( id )
	endfunction
endcustomize

class Order
	var name = ""
	var price = 0
	var tags as String[]
endclass

unsafe function TestPath( ) as String
	return "basically_json_elements_" + getpid( ) as String + ".json"
endfunction

function view_of( readonly text as String ) as Int64
	var total = 0
	foreach order in std.json.Elements( of Order )( std.as_bytes( text ) )
		total = total + order.price
	next
	return total
endfunction

' Reads text, and says why it is refused and after how many elements
function refused( readonly text as String )
	var count = 0
	try
		foreach _ in std.json.Elements( of Int64 )( std.as_bytes( text ) )
			count = count + 1
		next
		std.io.println( "read {}", count )
	catch( e as std.json.ParseError )
		std.io.println( "{} after {}", e.reason, count )
	endtry
endfunction

unsafe function Main( )
	readonly var orders = "[{\"name\":\"a\",\"price\":2,\"tags\":[\"x]\",\"\\\"[\"]},{\"price\":3,\"name\":\"b\",\"tags\":[]}]"
	foreach order in std.json.Elements( of Order )( std.as_bytes( orders ) )
		std.io.println( "{} {} {}", order.name, order.price, order.tags.size( ) )
	next
	std.io.println( "total {}", view_of( orders ) )

	readonly var numbers = " [ 123, 456 , 789 ] "
	var items = std.json.Elements( of Int64 )( std.as_bytes( numbers ) )
	std.io.println( "{} {}", items.has_more( ), items.has_more( ) )
	std.io.println( "pulled {} {}", items.pull( ), items.pull( ) )
	std.io.println( "{}", items.has_more( ) )
	std.io.println( "pulled {}", items.pull( ) )
	std.io.println( "{}", items.has_more( ) )

	readonly var nested = "[[1,2],[],[3]]"
	foreach row in std.json.Elements( of Int64[] )( std.as_bytes( nested ) )
		std.io.println( "row {}", row.size( ) )
	next

	readonly var words = "[\"a,b\",\"[c]\"]"
	foreach word in std.json.Elements( of String )( std.as_bytes( words ) )
		std.io.println( "word {}", word )
	next

	readonly var deep = "{\"skip\":[{\"result\":1}],\"result\":{\"count\":2,\"orders\":[7,8]},\"tail\":nonsense}"
	foreach n in std.json.Elements( of Int64 )( std.as_bytes( deep ), "result.orders" )
		std.io.println( "at path {}", n )
	next

	refused( "[]" )
	refused( " [ ] " )
	refused( "[1]" )
	refused( "[] x" )
	refused( "[1] x" )
	refused( "[1,2] x" )
	refused( "[1,2,\"x\"]" )
	refused( "[1,2,]" )
	refused( "[1 2]" )
	refused( "[1,2" )
	refused( "[1," )
	refused( "[" )
	refused( "{}" )
	refused( "" )

	' Nothing after a break is looked at
	readonly var broken = "[1,2,oops oops"
	foreach n in std.json.Elements( of Int64 )( std.as_bytes( broken ) )
		std.io.println( "before break {}", n )
		break
	next

	try
		var missing = std.json.Elements( of Int64 )( std.as_bytes( deep ), "result.none" )
		std.io.println( "{}", missing.has_more( ) )
	catch( e as std.json.ParseError )
		std.io.println( "{}", e.reason )
	endtry

	readonly var owners = "[{\"id\":4},{\"id\":5}]"
	foreach owner in std.json.Elements( of Owner )( std.as_bytes( owners ) )
		std.io.println( "owner {}", owner.id )
	next

	var path = TestPath( )
	var out = std.io.File( path, "w" )
	out.write( "[9,10]" )
	out.close( )
	var file = std.io.MappedFile( path )
	file.read( function( bytes )
		foreach n in std.json.Elements( of Int64 )( bytes.view( ) )
			std.io.println( "mapped {}", n )
		next
	endfunction )
	_ = delete_file( path )

	' More than a window of the index
	var big = "["
	for i = 0 to 20000
		big = big + "{\"name\":\"n\",\"price\":1,\"tags\":[\"t\",\"u\"]},"
	next
	big = big + "{\"name\":\"n\",\"price\":1,\"tags\":[]}]"
	std.io.println( "total {}", view_of( big ) )
endfunction

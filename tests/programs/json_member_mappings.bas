' EXPECT: exit 0
' OUTPUT: {"born":"29/02/2024","plain":"2024-02-29","maybe":"29.02.24","list":["29/02/2024"],"by_name":{"a":"29/02/2024"},"at":"13:14 on 2024-02-29","days":"Thu 29 Feb 2024","bag":[1,2]}
' OUTPUT: true
' OUTPUT: 8 invalid_date
' OUTPUT: 8 invalid_date
' OUTPUT: 2024-02-29 2024-02-29
' A member that picks its value mapping, and dates with a pattern
import std.calendar
import std.hash_map
import std.json
import std.json_date
import std.time

class Bag
	private var items as Int64[]

	function add( item as Int64 )
		items.append( item )
	endfunction

	function size( ) as Int64
		return items.size( )
	endfunction

	function at( index as Int64 ) as Int64
		return items[index]
	endfunction
endclass

' It has no takes, so it is for the member's own type
class Items
	function write( of O, C )( out as O mutable, readonly bag, values as C )
		out.open( "[" )
		for n = 0 to bag.size( )
			out.separate( n = 0 )
			values.write( out, bag.at( n ) )
		next
		out.close( "]" )
	endfunction

	function parse( of R, C )( T as Type const, reader as R mutable, values as C ) as T
		var bag as T
		reader.begin_array( )
		while reader.has_element( )
			bag.add( values.parse( Int64, reader ) )
		wend
		return bag
	endfunction
endclass

const items = Items( )

class Person
	@std.json.date( "%d/%m/%Y" ) var born as std.calendar.YearMonthDay
	var plain as std.calendar.YearMonthDay
	@std.json.date( "%d.%m.%y" ) var maybe as Optional( of std.calendar.YearMonthDay )
	@std.json.date( "%d/%m/%Y" ) var list as std.calendar.YearMonthDay[]
	@std.json.date( "%d/%m/%Y" ) var by_name as std.HashMap( of String, std.calendar.YearMonthDay )
	@std.json.date( "%H:%M on %F" ) var at as std.time.SysSeconds
	@std.json.date( "%a %d %b %Y" ) var days as std.time.SysDays
	@items var bag as Bag
endclass

function check( readonly text )
	try
		_ = std.json.from_json( Person, text )
		std.io.println( "read" )
	catch( e as std.json.ParseError )
		std.io.println( "{} {}", e.offset, e.reason )
	endtry
endfunction

function Main( ) as Int32
	var date = std.calendar.YearMonthDay( 2024, 2, 29 )
	var person as Person
	person.born = date
	person.plain = date
	person.maybe = Optional( of std.calendar.YearMonthDay )( date )
	person.list.append( date )
	person.by_name["a"] = date
	person.at = date as std.time.SysDays + std.time.Seconds( 47640 )
	person.days = date as std.time.SysDays
	person.bag.add( 1 )
	person.bag.add( 2 )
	var text = std.json.to_json( person )
	std.io.println( text )
	std.io.println( std.json.to_json( std.json.from_json( Person, text ) ) = text )

	check( "{\"born\":\"2024-02-29\"}" )
	check( "{\"born\":\"29/02/2024 \"}" )

	var first = std.calendar.YearMonthDay( )
	var second = std.calendar.YearMonthDay( )
	_ = std.time.parse( "2024-02-29", first )
	var bytes = "2024-02-29" as Byte[]
	_ = std.time.parse( bytes, second )
	std.io.println( "{} {}", first, second )
	return 0
endfunction

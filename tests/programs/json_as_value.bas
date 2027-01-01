' EXPECT: exit 0
' OUTPUT: 7
' OUTPUT: {"user":7,"ids":[1,2],"big":"5","size":"large","day":"29/02/2024","tags":["a"],"maybe":null,"skips":"x"}
' OUTPUT: 8 4 9 large 29 b 0 y
' OUTPUT: 12
' OUTPUT: 12
' OUTPUT: "#3"
' OUTPUT: {"all":[5,"#6"]}
' OUTPUT: 0 unexpected_token
' Classes written as their one member, or the one thing a block names
import std.json
import std.json_date
import std.time
import std.calendar

@std.json.enum_string
enum Size
	small
	large
endenum

@std.json.as_value
class UserId
	var number = 0
endclass

@std.json.as_value
class BigId
	@std.json.quoted var number = 5
endclass

@std.json.as_value
class Shirt
	var size = Size.large
endclass

@std.json.as_value
class Birthday
	@std.json.date( "%d/%m/%Y" ) var day = std.time.SysDays( )
endclass

@std.json.as_value
class Tags
	var all as String[]
endclass

@std.json.as_value
class Maybe
	var held as Optional( of Int64 )
endclass

' An ignored member is not written, and reading gives it its default
@std.json.as_value
class Skips
	@std.json.ignored @std.json.default_value( 0 ) var count = 0
	var name = "x"
endclass

class All
	var user = UserId( 7 )
	var ids as UserId[]
	var big as BigId
	var size as Shirt
	var day as Birthday
	var tags as Tags
	var maybe as Maybe
	var skips as Skips
endclass

' A private member, made and read by a block that names it
class Count
	private var total as Int64

	function Count( total as Int64 )
		self.total = total
	endfunction

	function total_of( ) as Int64
		return total
	endfunction
endclass

@std.json.as_value
customize std.json.Mapping( of Count )
	member total

	function construct( total as Int64 ) as Count
		return Count( total )
	endfunction
endcustomize

class Code
	var number = 3
endclass

@std.json.as_value
customize std.json.Mapping( of Code )
	function text( readonly code as Code ) as String
		return "#" + ( code.number as String )
	endfunction

	function construct( text as String ) as Code
		return Code( text.size( ) )
	endfunction
endcustomize

variant Either
	Id as UserId
	Text as Code
endvariant

class Holder
	@std.json.untagged var all as Either[]
endclass

function Main( ) as Int32
	std.io.println( std.json.to_json( UserId( 7 ) ) )

	var all as All
	all.ids.append( UserId( 1 ) )
	all.ids.append( UserId( 2 ) )
	all.tags.all.append( "a" )
	all.day.day = std.calendar.YearMonthDay( 2024, 2, 29 ) as std.time.SysDays
	std.io.println( std.json.to_json( all ) )

	var back = std.json.from_json( All, "{\"user\":8,\"ids\":[3,4],\"big\":\"9\",\"size\":\"large\",\"day\":\"29/02/2024\",\"tags\":[\"b\"],\"maybe\":0,\"skips\":\"y\"}" )
	std.io.println( "{} {} {} {} {} {} {} {}", back.user.number, back.ids[1].number, back.big.number, back.size.size, std.calendar.YearMonthDay( back.day.day ).day( ), back.tags.all[0], back.maybe.held.value( ), back.skips.name )

	std.io.println( std.json.to_json( Count( 12 ) ) )
	std.io.println( std.json.from_json( Count, "12" ).total_of( ) )
	std.io.println( std.json.to_json( Code( ) ) )
	var mixed as Either[]
	mixed.append( Either.Id( UserId( 5 ) ) )
	mixed.append( Either.Text( Code( 6 ) ) )
	std.io.println( std.json.to_json( Holder( mixed ) ) )

	try
		_ = std.json.from_json( UserId, "{\"number\":7}" )
	catch( e as std.json.ParseError )
		std.io.println( "{} {}", e.offset, e.reason )
	endtry
	return 0
endfunction

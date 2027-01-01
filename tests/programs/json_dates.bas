' EXPECT: exit 0
' OUTPUT: "2024-02-29"
' OUTPUT: {"born":"2000-01-31","day":"2024-02-29","seconds":"2024-02-29T13:14:15Z","millis":"2024-02-29T13:14:15.250Z","maybe":["2001-02-03"]}
' OUTPUT: true
' OUTPUT: 2024-02-29 11:34:56
' OUTPUT: 0 invalid_date
' OUTPUT: 0 invalid_date
' OUTPUT: 0 invalid_date
' OUTPUT: 0 unexpected_token
' OUTPUT: not written
' Dates and times as ISO 8601 strings
import std.calendar
import std.json
import std.json_date
import std.time

alias SysMilliseconds = std.time.BasicTimePoint( of std.time.SystemClock, std.time.Milliseconds )

class Event
	var born = std.calendar.YearMonthDay( 2000, 1, 31 )
	var day as std.time.SysDays
	var seconds as std.time.SysSeconds
	var millis as SysMilliseconds
	var maybe as Optional( of std.calendar.YearMonthDay )[]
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
	var date = std.calendar.YearMonthDay( 2024, 2, 29 )
	std.io.println( std.json.to_json( date ) )

	var event as Event
	event.day = date as std.time.SysDays
	event.seconds = date as std.time.SysDays + std.time.Seconds( 47655 )
	event.millis = date as std.time.SysDays + std.time.Milliseconds( 47655250 )
	event.maybe.append( Optional( of std.calendar.YearMonthDay )( std.calendar.YearMonthDay( 2001, 2, 3 ) ) )
	var text = std.json.to_json( event )
	std.io.println( text )
	std.io.println( std.json.to_json( std.json.from_json( Event, text ) ) = text )

	var time = std.json.from_json( std.time.SysSeconds, "\"2024-02-29T12:34:56+01:00\"" )
	std.io.println( "{}", time )

	check( std.calendar.YearMonthDay, "\"2023-02-29\"" )
	check( std.calendar.YearMonthDay, "\"2024-02-29T10:00Z\"" )
	check( std.time.SysSeconds, "\"yesterday\"" )
	check( std.calendar.YearMonthDay, "20240229" )

	try
		_ = std.json.to_json( std.calendar.YearMonthDay( 2023, 2, 29 ) )
	catch( e as std.json.Error )
		_ = e
		std.io.println( "not written" )
	endtry
	return 0
endfunction

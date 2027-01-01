' EXPECT: exit 0
' OUTPUT: {"wait":90,"precise":1.5,"days":3,"months":14,"year":2024,"month":2,"day":29}
' OUTPUT: {"ym":"2024-02","md":"02-29","weekday":"Thu","local":"2024-02-29T13:14:15","utc":"2024-02-29T13:14:15","gps":"2024-02-29T13:14:15"}
' OUTPUT: true
' OUTPUT: true
' OUTPUT: 0 number_out_of_range
' OUTPUT: 0 invalid_date
' OUTPUT: 0 invalid_date
' Durations and the parts of a date as numbers, and calendar types and other
' clocks as strings
import std.calendar
import std.json
import std.json_date
import std.time

alias LocalSeconds = std.time.BasicTimePoint( of std.time.LocalClock, std.time.Seconds )
alias UtcSeconds = std.time.BasicTimePoint( of std.time.UtcClock, std.time.Seconds )
alias GpsSeconds = std.time.BasicTimePoint( of std.time.GpsClock, std.time.Seconds )
alias Fraction = std.time.BasicDuration( of Float64, std.One )

class Spans
	var wait = std.time.Seconds( 90 )
	var precise = Fraction( 1.5 )
	var days = std.time.Days( 3 )
	var months = std.time.Months( 14 )
	var year = std.calendar.Year( 2024 )
	var month = std.calendar.Month( 2 )
	var day = std.calendar.Day( 29 )
endclass

class Others
	var ym as std.calendar.YearMonth
	var md as std.calendar.MonthDay
	var weekday as std.calendar.Weekday
	var local as LocalSeconds
	var utc as UtcSeconds
	var gps as GpsSeconds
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
	var spans as Spans
	var text = std.json.to_json( spans )
	std.io.println( text )

	var others = std.json.from_json( Others, "{\"ym\":\"2024-02\",\"md\":\"02-29\",\"weekday\":\"Thu\",\"local\":\"2024-02-29T13:14:15\",\"utc\":\"2024-02-29T13:14:15\",\"gps\":\"2024-02-29T13:14:15\"}" )
	var written = std.json.to_json( others )
	std.io.println( written )
	std.io.println( std.json.to_json( std.json.from_json( Spans, text ) ) = text )
	std.io.println( std.json.to_json( std.json.from_json( Others, written ) ) = written )

	check( std.calendar.Month, "13" )
	check( LocalSeconds, "\"2024-02-29T13:14:15Z\"" )
	check( std.calendar.YearMonth, "\"2024-13\"" )
	return 0
endfunction

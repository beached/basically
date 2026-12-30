' import std.calendar: dates.  The design is that of C++'s std::chrono, which came
' from Howard Hinnant's date library: a date is made from any numbers, and ok( )
' says whether there is such a date.  Counting days is done with a
' std.time.SysDays, which a date converts to and from
import std.time

' For a Day, Month or Weekday, which are never this: a number that is not one
function __SmallNumber( value as Int64 ) as UInt8
	if value < 0 or value > 255 then
		return 255 as UInt8
	endif
	return value as UInt8
endfunction

namespace std.calendar
	' Stands for the last one: February / last, Sunday[last]
	class LastSpec
	endclass

	' A day of a month, 1 to 31
	class Day
		private var value = 0 as UInt8

		function Day( )
		endfunction

		function Day( number as Int64 )
			value = __SmallNumber( number )
		endfunction

		function number( ) as Int64
			return value as Int64
		endfunction

		function ok( ) as Boolean
			return number( ) >= 1 and number( ) <= 31
		endfunction

		operator as String
			if not ok( ) then
				return __Digits( number( ), 2 ) + " is not a valid day"
			endif
			return __Digits( number( ), 2 )
		endoperator

		' As a pattern of % and letters says
		function format( readonly pattern as String ) as String
			var fields = __TimeFields( )
			fields.day = number( )
			return __FormatTime( fields, __letters, pattern )
		endfunction

		const __letters = "de"

		function __Decimals( ) as Int64
			return 0
		endfunction

		function __Take( readonly parsed as __ParsedTime ) as Boolean
			if parsed.day = __not_read then
				return false
			endif
			value = parsed.day as UInt8
			return true
		endfunction
	endclass

	' A month, 1 to 12
	class Month
		private var value = 0 as UInt8

		function Month( )
		endfunction

		function Month( number as Int64 )
			value = __SmallNumber( number )
		endfunction

		function number( ) as Int64
			return value as Int64
		endfunction

		function ok( ) as Boolean
			return number( ) >= 1 and number( ) <= 12
		endfunction

		operator as String
			if not ok( ) then
				return number( ) as String + " is not a valid month"
			endif
			switch number( )
			case 1
				return "Jan"
			case 2
				return "Feb"
			case 3
				return "Mar"
			case 4
				return "Apr"
			case 5
				return "May"
			case 6
				return "Jun"
			case 7
				return "Jul"
			case 8
				return "Aug"
			case 9
				return "Sep"
			case 10
				return "Oct"
			case 11
				return "Nov"
			endswitch
			return "Dec"
		endoperator

		' As a pattern of % and letters says
		function format( readonly pattern as String ) as String
			var fields = __TimeFields( )
			fields.month = number( )
			return __FormatTime( fields, __letters, pattern )
		endfunction

		const __letters = "bBhm"

		function __Decimals( ) as Int64
			return 0
		endfunction

		function __Take( readonly parsed as __ParsedTime ) as Boolean
			if parsed.month = __not_read then
				return false
			endif
			value = parsed.month as UInt8
			return true
		endfunction
	endclass

	' A year, -32767 to 32767, where 0 is 1 BC
	class Year
		private var value = 0 as Int16

		function Year( )
		endfunction

		function Year( number as Int64 )
			if number < -32767 or number > 32767 then
				value = -32768 as Int16
			else
				value = number as Int16
			endif
		endfunction

		function number( ) as Int64
			return value as Int64
		endfunction

		function ok( ) as Boolean
			return number( ) <> -32768
		endfunction

		function is_leap( ) as Boolean
			return number( ) % 4 = 0 and ( number( ) % 100 <> 0 or number( ) % 400 = 0 )
		endfunction

		operator as String
			if not ok( ) then
				return __YearText( number( ) ) + " is not a valid year"
			endif
			return __YearText( number( ) )
		endoperator

		' As a pattern of % and letters says
		function format( readonly pattern as String ) as String
			var fields = __TimeFields( )
			fields.year = number( )
			return __FormatTime( fields, __letters, pattern )
		endfunction

		const __letters = "CyY"

		function __Decimals( ) as Int64
			return 0
		endfunction

		function __Take( readonly parsed as __ParsedTime ) as Boolean
			if parsed.year = __not_read then
				return false
			endif
			value = parsed.year as Int16
			return true
		endfunction
	endclass

	' A day of the week, 0 to 6 from Sunday.  7 is Sunday as well
	class Weekday
		private var value = 0 as UInt8

		function Weekday( )
		endfunction

		function Weekday( number as Int64 )
			value = __SmallNumber( number )
			if number = 7 then
				value = 0
			endif
		endfunction

		function Weekday( readonly days as std.time.SysDays )
			' 1970-01-01 was a Thursday
			var since = days.time_since_epoch( ).count( ) + 4
			value = ( since - __FloorDivide( since, 7 ) * 7 ) as UInt8
		endfunction

		function Weekday( readonly days as std.time.LocalDays )
			value = std.calendar.Weekday( std.time.SysDays( days.time_since_epoch( ) ) ).number( ) as UInt8
		endfunction

		function number( ) as Int64
			return value as Int64
		endfunction

		function ok( ) as Boolean
			return number( ) <= 6
		endfunction

		' 1 to 7 from Monday, as in ISO 8601
		function iso_number( ) as Int64
			if value = 0 as UInt8 then
				return 7
			endif
			return number( )
		endfunction

		' The index-th of a month, 1 to 5, or the last
		operator []( index as Int64 ) as std.calendar.WeekdayIndexed
			return std.calendar.WeekdayIndexed( self, index )
		endoperator

		operator []( readonly index as std.calendar.LastSpec ) as std.calendar.WeekdayLast
			return std.calendar.WeekdayLast( self )
		endoperator

		operator as String
			if not ok( ) then
				return number( ) as String + " is not a valid weekday"
			endif
			switch number( )
			case 0
				return "Sun"
			case 1
				return "Mon"
			case 2
				return "Tue"
			case 3
				return "Wed"
			case 4
				return "Thu"
			case 5
				return "Fri"
			endswitch
			return "Sat"
		endoperator

		' As a pattern of % and letters says
		function format( readonly pattern as String ) as String
			var fields = __TimeFields( )
			fields.weekday = number( )
			return __FormatTime( fields, __letters, pattern )
		endfunction

		const __letters = "aAuw"

		function __Decimals( ) as Int64
			return 0
		endfunction

		function __Take( readonly parsed as __ParsedTime ) as Boolean
			if parsed.weekday = __not_read then
				return false
			endif
			value = parsed.weekday as UInt8
			return true
		endfunction
	endclass

	' Such as Sunday[2], the second Sunday of a month
	class WeekdayIndexed
		private var weekday_part as std.calendar.Weekday
		private var index_part = 0 as UInt8

		function WeekdayIndexed( )
		endfunction

		function WeekdayIndexed( readonly weekday as std.calendar.Weekday, index as Int64 )
			weekday_part = weekday
			index_part = __SmallNumber( index )
		endfunction

		function weekday( ) as std.calendar.Weekday
			return weekday_part
		endfunction

		function index( ) as Int64
			return index_part as Int64
		endfunction

		function ok( ) as Boolean
			return weekday_part.ok( ) and index( ) >= 1 and index( ) <= 5
		endfunction

		operator as String
			if index( ) < 1 or index( ) > 5 then
				return weekday_part as String + "[" + index( ) as String + " is not a valid index]"
			endif
			return weekday_part as String + "[" + index( ) as String + "]"
		endoperator
	endclass

	' Such as Sunday[last], the last Sunday of a month
	class WeekdayLast
		private var weekday_part as std.calendar.Weekday

		function WeekdayLast( )
		endfunction

		function WeekdayLast( readonly weekday as std.calendar.Weekday )
			weekday_part = weekday
		endfunction

		function weekday( ) as std.calendar.Weekday
			return weekday_part
		endfunction

		function ok( ) as Boolean
			return weekday_part.ok( )
		endfunction

		operator as String
			return weekday_part as String + "[last]"
		endoperator
	endclass

	' Such as February / 29, a day of any year
	class MonthDay
		private var month_part as std.calendar.Month
		private var day_part as std.calendar.Day

		function MonthDay( )
		endfunction

		function MonthDay( readonly month as std.calendar.Month, readonly day as std.calendar.Day )
			month_part = month
			day_part = day
		endfunction

		function month( ) as std.calendar.Month
			return month_part
		endfunction

		function day( ) as std.calendar.Day
			return day_part
		endfunction

		function ok( ) as Boolean
			' A leap year has all that any year has
			return std.calendar.YearMonthDay( std.calendar.Year( 2000 ), month_part, day_part ).ok( )
		endfunction

		operator as String
			return month_part as String + "/" + day_part as String
		endoperator

		' As a pattern of % and letters says
		function format( readonly pattern as String ) as String
			var fields = __TimeFields( )
			fields.month = month_part.number( )
			fields.day = day_part.number( )
			return __FormatTime( fields, __letters, pattern )
		endfunction

		const __letters = "bBdehm"

		function __Decimals( ) as Int64
			return 0
		endfunction

		function __Take( readonly parsed as __ParsedTime ) as Boolean
			if parsed.month = __not_read or parsed.day = __not_read then
				return false
			endif
			var read = std.calendar.MonthDay( std.calendar.Month( parsed.month ), std.calendar.Day( parsed.day ) )
			if not read.ok( ) then
				return false
			endif
			self = read
			return true
		endfunction
	endclass

	' Such as February / last, the last day of a month of any year
	class MonthDayLast
		private var month_part as std.calendar.Month

		function MonthDayLast( )
		endfunction

		function MonthDayLast( readonly month as std.calendar.Month )
			month_part = month
		endfunction

		function month( ) as std.calendar.Month
			return month_part
		endfunction

		function ok( ) as Boolean
			return month_part.ok( )
		endfunction

		operator as String
			return month_part as String + "/last"
		endoperator
	endclass

	' Such as January / Monday[3], of any year
	class MonthWeekday
		private var month_part as std.calendar.Month
		private var weekday_part as std.calendar.WeekdayIndexed

		function MonthWeekday( )
		endfunction

		function MonthWeekday( readonly month as std.calendar.Month, readonly weekday as std.calendar.WeekdayIndexed )
			month_part = month
			weekday_part = weekday
		endfunction

		function month( ) as std.calendar.Month
			return month_part
		endfunction

		function weekday( ) as std.calendar.WeekdayIndexed
			return weekday_part
		endfunction

		function ok( ) as Boolean
			return month_part.ok( ) and weekday_part.ok( )
		endfunction

		operator as String
			return month_part as String + "/" + weekday_part as String
		endoperator
	endclass

	' Such as May / Monday[last], of any year
	class MonthWeekdayLast
		private var month_part as std.calendar.Month
		private var weekday_part as std.calendar.WeekdayLast

		function MonthWeekdayLast( )
		endfunction

		function MonthWeekdayLast( readonly month as std.calendar.Month, readonly weekday as std.calendar.WeekdayLast )
			month_part = month
			weekday_part = weekday
		endfunction

		function month( ) as std.calendar.Month
			return month_part
		endfunction

		function weekday( ) as std.calendar.WeekdayLast
			return weekday_part
		endfunction

		function ok( ) as Boolean
			return month_part.ok( ) and weekday_part.ok( )
		endfunction

		operator as String
			return month_part as String + "/" + weekday_part as String
		endoperator
	endclass

	' A month of a year
	class YearMonth
		private var year_part as std.calendar.Year
		private var month_part as std.calendar.Month

		function YearMonth( )
		endfunction

		function YearMonth( readonly year as std.calendar.Year, readonly month as std.calendar.Month )
			year_part = year
			month_part = month
		endfunction

		function year( ) as std.calendar.Year
			return year_part
		endfunction

		function month( ) as std.calendar.Month
			return month_part
		endfunction

		function ok( ) as Boolean
			return year_part.ok( ) and month_part.ok( )
		endfunction

		operator as String
			return year_part as String + "/" + month_part as String
		endoperator

		' As a pattern of % and letters says
		function format( readonly pattern as String ) as String
			var fields = __TimeFields( )
			fields.year = year_part.number( )
			fields.month = month_part.number( )
			return __FormatTime( fields, __letters, pattern )
		endfunction

		const __letters = "bBChmyY"

		function __Decimals( ) as Int64
			return 0
		endfunction

		function __Take( readonly parsed as __ParsedTime ) as Boolean
			if parsed.year = __not_read or parsed.month = __not_read then
				return false
			endif
			year_part = std.calendar.Year( parsed.year )
			month_part = std.calendar.Month( parsed.month )
			return true
		endfunction
	endclass

	' A date.  It can be one that does not exist, such as 2023-02-31, which is
	' what adding a month to 2023-01-31 gives.  ok( ) tells
	class YearMonthDay
		private var year_part as std.calendar.Year
		private var month_part as std.calendar.Month
		private var day_part as std.calendar.Day

		function YearMonthDay( )
		endfunction

		function YearMonthDay( readonly year as std.calendar.Year, readonly month as std.calendar.Month, readonly day as std.calendar.Day )
			year_part = year
			month_part = month
			day_part = day
		endfunction

		function YearMonthDay( year as Int64, month as Int64, day as Int64 )
			year_part = std.calendar.Year( year )
			month_part = std.calendar.Month( month )
			day_part = std.calendar.Day( day )
		endfunction

		function YearMonthDay( readonly last as std.calendar.YearMonthDayLast )
			year_part = last.year( )
			month_part = last.month( )
			day_part = last.day( )
		endfunction

		function YearMonthDay( readonly days as std.time.SysDays )
			var date = __CivilFromDays( days.time_since_epoch( ).count( ) )
			year_part = std.calendar.Year( date.year )
			month_part = std.calendar.Month( date.month )
			day_part = std.calendar.Day( date.day )
		endfunction

		function YearMonthDay( readonly days as std.time.LocalDays )
			var date = __CivilFromDays( days.time_since_epoch( ).count( ) )
			year_part = std.calendar.Year( date.year )
			month_part = std.calendar.Month( date.month )
			day_part = std.calendar.Day( date.day )
		endfunction

		function year( ) as std.calendar.Year
			return year_part
		endfunction

		function month( ) as std.calendar.Month
			return month_part
		endfunction

		function day( ) as std.calendar.Day
			return day_part
		endfunction

		function ok( ) as Boolean
			return year_part.ok( ) and month_part.ok( ) and day_part.number( ) >= 1 and day_part.number( ) <= std.calendar.YearMonthDayLast( year_part, month_part ).day( ).number( )
		endfunction

		operator as std.time.SysDays
			' A day that the month does not have is that many days after the month's
			' first, so 2023-02-31 is 2023-03-03
			if not year_part.ok( ) or not month_part.ok( ) then
				precondition_violation( "year or month is not valid" )
			endif
			return std.time.SysDays( std.time.Days( __DaysFromCivil( year_part.number( ), month_part.number( ), 1 ) + day_part.number( ) - 1 ) )
		endoperator

		operator as std.time.LocalDays
			return std.time.LocalDays( ( self as std.time.SysDays ).time_since_epoch( ) )
		endoperator

		operator as String
			var text = __YearText( year_part.number( ) ) + "-" + __Digits( month_part.number( ), 2 ) + "-" + __Digits( day_part.number( ), 2 )
			if not ok( ) then
				return text + " is not a valid date"
			endif
			return text
		endoperator

		' As a pattern of % and letters says
		function format( readonly pattern as String ) as String
			var fields = __TimeFields( )
			fields.year = year_part.number( )
			fields.month = month_part.number( )
			fields.day = day_part.number( )
			if ok( ) then
				fields.set_days( ( self as std.time.SysDays ).time_since_epoch( ).count( ) )
			endif
			return __FormatTime( fields, __letters, pattern )
		endfunction

		const __letters = "aAbBCdDeFgGhjmuUVwWxyY"

		function __Decimals( ) as Int64
			return 0
		endfunction

		function __Take( readonly parsed as __ParsedTime ) as Boolean
			if parsed.days = __not_read then
				return false
			endif
			year_part = std.calendar.Year( parsed.year )
			month_part = std.calendar.Month( parsed.month )
			day_part = std.calendar.Day( parsed.day )
			return true
		endfunction
	endclass

	' The last day of a month of a year
	class YearMonthDayLast
		private var year_part as std.calendar.Year
		private var month_part as std.calendar.Month

		function YearMonthDayLast( )
		endfunction

		function YearMonthDayLast( readonly year as std.calendar.Year, readonly month as std.calendar.Month )
			year_part = year
			month_part = month
		endfunction

		function year( ) as std.calendar.Year
			return year_part
		endfunction

		function month( ) as std.calendar.Month
			return month_part
		endfunction

		function ok( ) as Boolean
			return year_part.ok( ) and month_part.ok( )
		endfunction

		function day( ) as std.calendar.Day
			switch month_part.number( )
			case 2
				if year_part.is_leap( ) then
					return std.calendar.Day( 29 )
				endif
				return std.calendar.Day( 28 )
			case 4, 6, 9, 11
				return std.calendar.Day( 30 )
			endswitch
			return std.calendar.Day( 31 )
		endfunction

		operator as std.time.SysDays
			return std.calendar.YearMonthDay( year_part, month_part, day( ) ) as std.time.SysDays
		endoperator

		operator as std.time.LocalDays
			return std.time.LocalDays( ( self as std.time.SysDays ).time_since_epoch( ) )
		endoperator

		operator as String
			return year_part as String + "/" + month_part as String + "/last"
		endoperator

		' As a pattern of % and letters says
		function format( readonly pattern as String ) as String
			var fields = __TimeFields( )
			fields.set_days( ( self as std.time.SysDays ).time_since_epoch( ).count( ) )
			return __FormatTime( fields, __letters, pattern )
		endfunction

		const __letters = "aAbBCdDeFgGhjmuUVwWxyY"
	endclass

	' Such as the second Sunday of a month of a year
	class YearMonthWeekday
		private var year_part as std.calendar.Year
		private var month_part as std.calendar.Month
		private var weekday_part as std.calendar.WeekdayIndexed

		function YearMonthWeekday( )
		endfunction

		function YearMonthWeekday( readonly year as std.calendar.Year, readonly month as std.calendar.Month, readonly weekday as std.calendar.WeekdayIndexed )
			year_part = year
			month_part = month
			weekday_part = weekday
		endfunction

		function YearMonthWeekday( readonly days as std.time.SysDays )
			var date = std.calendar.YearMonthDay( days )
			year_part = date.year( )
			month_part = date.month( )
			weekday_part = std.calendar.Weekday( days )[( date.day( ).number( ) - 1 ) / 7 + 1]
		endfunction

		function year( ) as std.calendar.Year
			return year_part
		endfunction

		function month( ) as std.calendar.Month
			return month_part
		endfunction

		function weekday( ) as std.calendar.WeekdayIndexed
			return weekday_part
		endfunction

		function ok( ) as Boolean
			if not year_part.ok( ) or not month_part.ok( ) or not weekday_part.ok( ) then
				return false
			endif
			return weekday_part.index( ) < 5 or std.calendar.YearMonthDay( self as std.time.SysDays ).month( ) = month_part
		endfunction

		operator as std.time.SysDays
			var first = std.calendar.YearMonthDay( year_part, month_part, std.calendar.Day( 1 ) ) as std.time.SysDays
			return first + ( weekday_part.weekday( ) - std.calendar.Weekday( first ) ) + std.time.Days( ( weekday_part.index( ) - 1 ) * 7 )
		endoperator

		operator as std.time.LocalDays
			return std.time.LocalDays( ( self as std.time.SysDays ).time_since_epoch( ) )
		endoperator

		operator as String
			return year_part as String + "/" + month_part as String + "/" + weekday_part as String
		endoperator

		' As a pattern of % and letters says
		function format( readonly pattern as String ) as String
			var fields = __TimeFields( )
			fields.set_days( ( self as std.time.SysDays ).time_since_epoch( ).count( ) )
			return __FormatTime( fields, __letters, pattern )
		endfunction

		const __letters = "aAbBCdDeFgGhjmuUVwWxyY"
	endclass

	' Such as the last Sunday of a month of a year
	class YearMonthWeekdayLast
		private var year_part as std.calendar.Year
		private var month_part as std.calendar.Month
		private var weekday_part as std.calendar.WeekdayLast

		function YearMonthWeekdayLast( )
		endfunction

		function YearMonthWeekdayLast( readonly year as std.calendar.Year, readonly month as std.calendar.Month, readonly weekday as std.calendar.WeekdayLast )
			year_part = year
			month_part = month
			weekday_part = weekday
		endfunction

		function year( ) as std.calendar.Year
			return year_part
		endfunction

		function month( ) as std.calendar.Month
			return month_part
		endfunction

		function weekday( ) as std.calendar.WeekdayLast
			return weekday_part
		endfunction

		function ok( ) as Boolean
			return year_part.ok( ) and month_part.ok( ) and weekday_part.ok( )
		endfunction

		operator as std.time.SysDays
			var final_day = std.calendar.YearMonthDayLast( year_part, month_part ) as std.time.SysDays
			return final_day - ( std.calendar.Weekday( final_day ) - weekday_part.weekday( ) )
		endoperator

		operator as std.time.LocalDays
			return std.time.LocalDays( ( self as std.time.SysDays ).time_since_epoch( ) )
		endoperator

		operator as String
			return year_part as String + "/" + month_part as String + "/" + weekday_part as String
		endoperator

		' As a pattern of % and letters says
		function format( readonly pattern as String ) as String
			var fields = __TimeFields( )
			fields.set_days( ( self as std.time.SysDays ).time_since_epoch( ).count( ) )
			return __FormatTime( fields, __letters, pattern )
		endfunction

		const __letters = "aAbBCdDeFgGhjmuUVwWxyY"
	endclass

	const last = std.calendar.LastSpec( )

	const January = std.calendar.Month( 1 )
	const February = std.calendar.Month( 2 )
	const March = std.calendar.Month( 3 )
	const April = std.calendar.Month( 4 )
	const May = std.calendar.Month( 5 )
	const June = std.calendar.Month( 6 )
	const July = std.calendar.Month( 7 )
	const August = std.calendar.Month( 8 )
	const September = std.calendar.Month( 9 )
	const October = std.calendar.Month( 10 )
	const November = std.calendar.Month( 11 )
	const December = std.calendar.Month( 12 )

	const Sunday = std.calendar.Weekday( 0 )
	const Monday = std.calendar.Weekday( 1 )
	const Tuesday = std.calendar.Weekday( 2 )
	const Wednesday = std.calendar.Weekday( 3 )
	const Thursday = std.calendar.Weekday( 4 )
	const Friday = std.calendar.Weekday( 5 )
	const Saturday = std.calendar.Weekday( 6 )
endnamespace

' Dates are written with /, starting with a year, a month or a day: Year( 2024 ) /
' February / 29, February / 29 / 2024 and Day( 29 ) / February / 2024 are the same.
' A year or month that is not first, and a day that is last, can be a number
operator /( readonly lhs as std.calendar.Year, readonly rhs as std.calendar.Month ) precedence 3 as std.calendar.YearMonth
	return std.calendar.YearMonth( lhs, rhs )
endoperator

operator /( readonly lhs as std.calendar.Year, rhs as Int64 ) precedence 3 as std.calendar.YearMonth
	return std.calendar.YearMonth( lhs, std.calendar.Month( rhs ) )
endoperator

operator /( readonly lhs as std.calendar.YearMonth, readonly rhs as std.calendar.Day ) precedence 3 as std.calendar.YearMonthDay
	return std.calendar.YearMonthDay( lhs.year( ), lhs.month( ), rhs )
endoperator

operator /( readonly lhs as std.calendar.Month, readonly rhs as std.calendar.Day ) precedence 3 as std.calendar.MonthDay
	return std.calendar.MonthDay( lhs, rhs )
endoperator

operator /( readonly lhs as std.calendar.Day, readonly rhs as std.calendar.Month ) precedence 3 as std.calendar.MonthDay
	return std.calendar.MonthDay( rhs, lhs )
endoperator

operator /( readonly lhs as std.calendar.MonthDay, readonly rhs as std.calendar.Year ) precedence 3 as std.calendar.YearMonthDay
	return std.calendar.YearMonthDay( rhs, lhs.month( ), lhs.day( ) )
endoperator

operator /( readonly lhs as std.calendar.MonthDay, rhs as Int64 ) precedence 3 as std.calendar.YearMonthDay
	return std.calendar.YearMonthDay( std.calendar.Year( rhs ), lhs.month( ), lhs.day( ) )
endoperator

operator /( readonly lhs as std.calendar.Year, readonly rhs as std.calendar.MonthDay ) precedence 3 as std.calendar.YearMonthDay
	return std.calendar.YearMonthDay( lhs, rhs.month( ), rhs.day( ) )
endoperator

operator /( readonly lhs as std.calendar.YearMonth, readonly rhs as std.calendar.LastSpec ) precedence 3 as std.calendar.YearMonthDayLast
	return std.calendar.YearMonthDayLast( lhs.year( ), lhs.month( ) )
endoperator

operator /( readonly lhs as std.calendar.Month, readonly rhs as std.calendar.LastSpec ) precedence 3 as std.calendar.MonthDayLast
	return std.calendar.MonthDayLast( lhs )
endoperator

operator /( readonly lhs as std.calendar.LastSpec, readonly rhs as std.calendar.Month ) precedence 3 as std.calendar.MonthDayLast
	return std.calendar.MonthDayLast( rhs )
endoperator

operator /( readonly lhs as std.calendar.LastSpec, rhs as Int64 ) precedence 3 as std.calendar.MonthDayLast
	return std.calendar.MonthDayLast( std.calendar.Month( rhs ) )
endoperator

operator /( readonly lhs as std.calendar.MonthDayLast, readonly rhs as std.calendar.Year ) precedence 3 as std.calendar.YearMonthDayLast
	return std.calendar.YearMonthDayLast( rhs, lhs.month( ) )
endoperator

operator /( readonly lhs as std.calendar.MonthDayLast, rhs as Int64 ) precedence 3 as std.calendar.YearMonthDayLast
	return std.calendar.YearMonthDayLast( std.calendar.Year( rhs ), lhs.month( ) )
endoperator

operator /( readonly lhs as std.calendar.Year, readonly rhs as std.calendar.MonthDayLast ) precedence 3 as std.calendar.YearMonthDayLast
	return std.calendar.YearMonthDayLast( lhs, rhs.month( ) )
endoperator

operator /( readonly lhs as std.calendar.YearMonth, readonly rhs as std.calendar.WeekdayIndexed ) precedence 3 as std.calendar.YearMonthWeekday
	return std.calendar.YearMonthWeekday( lhs.year( ), lhs.month( ), rhs )
endoperator

operator /( readonly lhs as std.calendar.Month, readonly rhs as std.calendar.WeekdayIndexed ) precedence 3 as std.calendar.MonthWeekday
	return std.calendar.MonthWeekday( lhs, rhs )
endoperator

operator /( readonly lhs as std.calendar.WeekdayIndexed, readonly rhs as std.calendar.Month ) precedence 3 as std.calendar.MonthWeekday
	return std.calendar.MonthWeekday( rhs, lhs )
endoperator

operator /( readonly lhs as std.calendar.WeekdayIndexed, rhs as Int64 ) precedence 3 as std.calendar.MonthWeekday
	return std.calendar.MonthWeekday( std.calendar.Month( rhs ), lhs )
endoperator

operator /( readonly lhs as std.calendar.MonthWeekday, readonly rhs as std.calendar.Year ) precedence 3 as std.calendar.YearMonthWeekday
	return std.calendar.YearMonthWeekday( rhs, lhs.month( ), lhs.weekday( ) )
endoperator

operator /( readonly lhs as std.calendar.MonthWeekday, rhs as Int64 ) precedence 3 as std.calendar.YearMonthWeekday
	return std.calendar.YearMonthWeekday( std.calendar.Year( rhs ), lhs.month( ), lhs.weekday( ) )
endoperator

operator /( readonly lhs as std.calendar.Year, readonly rhs as std.calendar.MonthWeekday ) precedence 3 as std.calendar.YearMonthWeekday
	return std.calendar.YearMonthWeekday( lhs, rhs.month( ), rhs.weekday( ) )
endoperator

operator /( readonly lhs as std.calendar.YearMonth, readonly rhs as std.calendar.WeekdayLast ) precedence 3 as std.calendar.YearMonthWeekdayLast
	return std.calendar.YearMonthWeekdayLast( lhs.year( ), lhs.month( ), rhs )
endoperator

operator /( readonly lhs as std.calendar.Month, readonly rhs as std.calendar.WeekdayLast ) precedence 3 as std.calendar.MonthWeekdayLast
	return std.calendar.MonthWeekdayLast( lhs, rhs )
endoperator

operator /( readonly lhs as std.calendar.WeekdayLast, readonly rhs as std.calendar.Month ) precedence 3 as std.calendar.MonthWeekdayLast
	return std.calendar.MonthWeekdayLast( rhs, lhs )
endoperator

operator /( readonly lhs as std.calendar.WeekdayLast, rhs as Int64 ) precedence 3 as std.calendar.MonthWeekdayLast
	return std.calendar.MonthWeekdayLast( std.calendar.Month( rhs ), lhs )
endoperator

operator /( readonly lhs as std.calendar.MonthWeekdayLast, readonly rhs as std.calendar.Year ) precedence 3 as std.calendar.YearMonthWeekdayLast
	return std.calendar.YearMonthWeekdayLast( rhs, lhs.month( ), lhs.weekday( ) )
endoperator

operator /( readonly lhs as std.calendar.MonthWeekdayLast, rhs as Int64 ) precedence 3 as std.calendar.YearMonthWeekdayLast
	return std.calendar.YearMonthWeekdayLast( std.calendar.Year( rhs ), lhs.month( ), lhs.weekday( ) )
endoperator

operator /( readonly lhs as std.calendar.Year, readonly rhs as std.calendar.MonthWeekdayLast ) precedence 3 as std.calendar.YearMonthWeekdayLast
	return std.calendar.YearMonthWeekdayLast( lhs, rhs.month( ), rhs.weekday( ) )
endoperator

operator /( readonly lhs as std.calendar.YearMonth, rhs as Int64 ) precedence 3 as std.calendar.YearMonthDay
	return std.calendar.YearMonthDay( lhs.year( ), lhs.month( ), std.calendar.Day( rhs ) )
endoperator

operator /( readonly lhs as std.calendar.Month, rhs as Int64 ) precedence 3 as std.calendar.MonthDay
	return std.calendar.MonthDay( lhs, std.calendar.Day( rhs ) )
endoperator

operator /( readonly lhs as std.calendar.Day, rhs as Int64 ) precedence 3 as std.calendar.MonthDay
	return std.calendar.MonthDay( std.calendar.Month( rhs ), lhs )
endoperator

' Months and years are counted, not measured: only the month and year change.
' Any unit that is a whole number of months will do
operator +( of R, P )( readonly lhs as std.calendar.YearMonth, rhs as std.time.BasicDuration( of R, P ) ) precedence 4 as std.calendar.YearMonth where P.Den = 1 and P.Num % 2629746 = 0 and not __is_float( R )
	var count = ( rhs.count( ) as Int64 ) * ( P.Num / 2629746 )
	var months = lhs.month( ).number( ) - 1 + count
	var years = __FloorDivide( months, 12 )
	return std.calendar.YearMonth( std.calendar.Year( lhs.year( ).number( ) + years ), std.calendar.Month( months - years * 12 + 1 ) )
endoperator

operator +( of R, P )( readonly lhs as std.time.BasicDuration( of R, P ), readonly rhs as std.calendar.YearMonth ) precedence 4 as std.calendar.YearMonth where P.Den = 1 and P.Num % 2629746 = 0 and not __is_float( R )
	return rhs + lhs
endoperator

operator +( of R, P )( readonly lhs as std.calendar.YearMonthDay, rhs as std.time.BasicDuration( of R, P ) ) precedence 4 as std.calendar.YearMonthDay where P.Den = 1 and P.Num % 2629746 = 0 and not __is_float( R )
	var count = ( rhs.count( ) as Int64 ) * ( P.Num / 2629746 )
	var moved = std.calendar.YearMonth( lhs.year( ), lhs.month( ) ) + std.time.Months( count )
	return std.calendar.YearMonthDay( moved.year( ), moved.month( ), lhs.day( ) )
endoperator

operator +( of R, P )( readonly lhs as std.time.BasicDuration( of R, P ), readonly rhs as std.calendar.YearMonthDay ) precedence 4 as std.calendar.YearMonthDay where P.Den = 1 and P.Num % 2629746 = 0 and not __is_float( R )
	return rhs + lhs
endoperator

operator +( of R, P )( readonly lhs as std.calendar.YearMonthDayLast, rhs as std.time.BasicDuration( of R, P ) ) precedence 4 as std.calendar.YearMonthDayLast where P.Den = 1 and P.Num % 2629746 = 0 and not __is_float( R )
	var count = ( rhs.count( ) as Int64 ) * ( P.Num / 2629746 )
	var moved = std.calendar.YearMonth( lhs.year( ), lhs.month( ) ) + std.time.Months( count )
	return std.calendar.YearMonthDayLast( moved.year( ), moved.month( ) )
endoperator

operator +( of R, P )( readonly lhs as std.time.BasicDuration( of R, P ), readonly rhs as std.calendar.YearMonthDayLast ) precedence 4 as std.calendar.YearMonthDayLast where P.Den = 1 and P.Num % 2629746 = 0 and not __is_float( R )
	return rhs + lhs
endoperator

operator +( of R, P )( readonly lhs as std.calendar.YearMonthWeekday, rhs as std.time.BasicDuration( of R, P ) ) precedence 4 as std.calendar.YearMonthWeekday where P.Den = 1 and P.Num % 2629746 = 0 and not __is_float( R )
	var count = ( rhs.count( ) as Int64 ) * ( P.Num / 2629746 )
	var moved = std.calendar.YearMonth( lhs.year( ), lhs.month( ) ) + std.time.Months( count )
	return std.calendar.YearMonthWeekday( moved.year( ), moved.month( ), lhs.weekday( ) )
endoperator

operator +( of R, P )( readonly lhs as std.time.BasicDuration( of R, P ), readonly rhs as std.calendar.YearMonthWeekday ) precedence 4 as std.calendar.YearMonthWeekday where P.Den = 1 and P.Num % 2629746 = 0 and not __is_float( R )
	return rhs + lhs
endoperator

operator +( of R, P )( readonly lhs as std.calendar.YearMonthWeekdayLast, rhs as std.time.BasicDuration( of R, P ) ) precedence 4 as std.calendar.YearMonthWeekdayLast where P.Den = 1 and P.Num % 2629746 = 0 and not __is_float( R )
	var count = ( rhs.count( ) as Int64 ) * ( P.Num / 2629746 )
	var moved = std.calendar.YearMonth( lhs.year( ), lhs.month( ) ) + std.time.Months( count )
	return std.calendar.YearMonthWeekdayLast( moved.year( ), moved.month( ), lhs.weekday( ) )
endoperator

operator +( of R, P )( readonly lhs as std.time.BasicDuration( of R, P ), readonly rhs as std.calendar.YearMonthWeekdayLast ) precedence 4 as std.calendar.YearMonthWeekdayLast where P.Den = 1 and P.Num % 2629746 = 0 and not __is_float( R )
	return rhs + lhs
endoperator

operator -( of R, P )( readonly lhs as std.calendar.YearMonth, rhs as std.time.BasicDuration( of R, P ) ) precedence 4 as std.calendar.YearMonth where P.Den = 1 and P.Num % 2629746 = 0 and not __is_float( R )
	var count = ( rhs.count( ) as Int64 ) * ( P.Num / 2629746 )
	return lhs + std.time.Months( -count )
endoperator

operator -( of R, P )( readonly lhs as std.calendar.YearMonthDay, rhs as std.time.BasicDuration( of R, P ) ) precedence 4 as std.calendar.YearMonthDay where P.Den = 1 and P.Num % 2629746 = 0 and not __is_float( R )
	var count = ( rhs.count( ) as Int64 ) * ( P.Num / 2629746 )
	return lhs + std.time.Months( -count )
endoperator

operator -( of R, P )( readonly lhs as std.calendar.YearMonthDayLast, rhs as std.time.BasicDuration( of R, P ) ) precedence 4 as std.calendar.YearMonthDayLast where P.Den = 1 and P.Num % 2629746 = 0 and not __is_float( R )
	var count = ( rhs.count( ) as Int64 ) * ( P.Num / 2629746 )
	return lhs + std.time.Months( -count )
endoperator

operator -( of R, P )( readonly lhs as std.calendar.YearMonthWeekday, rhs as std.time.BasicDuration( of R, P ) ) precedence 4 as std.calendar.YearMonthWeekday where P.Den = 1 and P.Num % 2629746 = 0 and not __is_float( R )
	var count = ( rhs.count( ) as Int64 ) * ( P.Num / 2629746 )
	return lhs + std.time.Months( -count )
endoperator

operator -( of R, P )( readonly lhs as std.calendar.YearMonthWeekdayLast, rhs as std.time.BasicDuration( of R, P ) ) precedence 4 as std.calendar.YearMonthWeekdayLast where P.Den = 1 and P.Num % 2629746 = 0 and not __is_float( R )
	var count = ( rhs.count( ) as Int64 ) * ( P.Num / 2629746 )
	return lhs + std.time.Months( -count )
endoperator

' The months from one to another
operator -( readonly lhs as std.calendar.YearMonth, readonly rhs as std.calendar.YearMonth ) precedence 4 as std.time.Months
	return std.time.Months( ( lhs.year( ).number( ) - rhs.year( ).number( ) ) * 12 + lhs.month( ).number( ) - rhs.month( ).number( ) )
endoperator

operator +( of R, P )( readonly lhs as std.calendar.Year, rhs as std.time.BasicDuration( of R, P ) ) precedence 4 as std.calendar.Year where P.Den = 1 and P.Num % 31556952 = 0 and not __is_float( R )
	var count = ( rhs.count( ) as Int64 ) * ( P.Num / 31556952 )
	return std.calendar.Year( lhs.number( ) + count )
endoperator

operator +( of R, P )( readonly lhs as std.time.BasicDuration( of R, P ), readonly rhs as std.calendar.Year ) precedence 4 as std.calendar.Year where P.Den = 1 and P.Num % 31556952 = 0 and not __is_float( R )
	return rhs + lhs
endoperator

operator -( of R, P )( readonly lhs as std.calendar.Year, rhs as std.time.BasicDuration( of R, P ) ) precedence 4 as std.calendar.Year where P.Den = 1 and P.Num % 31556952 = 0 and not __is_float( R )
	var count = ( rhs.count( ) as Int64 ) * ( P.Num / 31556952 )
	return std.calendar.Year( lhs.number( ) - count )
endoperator

operator -( readonly lhs as std.calendar.Year, readonly rhs as std.calendar.Year ) precedence 4 as std.time.Years
	return std.time.Years( lhs.number( ) - rhs.number( ) )
endoperator

operator +( of R, P )( readonly lhs as std.calendar.Day, rhs as std.time.BasicDuration( of R, P ) ) precedence 4 as std.calendar.Day where P.Den = 1 and P.Num % 86400 = 0 and not __is_float( R )
	var count = ( rhs.count( ) as Int64 ) * ( P.Num / 86400 )
	return std.calendar.Day( lhs.number( ) + count )
endoperator

operator +( of R, P )( readonly lhs as std.time.BasicDuration( of R, P ), readonly rhs as std.calendar.Day ) precedence 4 as std.calendar.Day where P.Den = 1 and P.Num % 86400 = 0 and not __is_float( R )
	return rhs + lhs
endoperator

operator -( of R, P )( readonly lhs as std.calendar.Day, rhs as std.time.BasicDuration( of R, P ) ) precedence 4 as std.calendar.Day where P.Den = 1 and P.Num % 86400 = 0 and not __is_float( R )
	var count = ( rhs.count( ) as Int64 ) * ( P.Num / 86400 )
	return std.calendar.Day( lhs.number( ) - count )
endoperator

operator -( readonly lhs as std.calendar.Day, readonly rhs as std.calendar.Day ) precedence 4 as std.time.Days
	return std.time.Days( lhs.number( ) - rhs.number( ) )
endoperator

' Months and weekdays go around: December + Months( 1 ) is January, and what is
' between two is never negative
operator +( of R, P )( readonly lhs as std.calendar.Month, rhs as std.time.BasicDuration( of R, P ) ) precedence 4 as std.calendar.Month where P.Den = 1 and P.Num % 2629746 = 0 and not __is_float( R )
	var count = ( rhs.count( ) as Int64 ) * ( P.Num / 2629746 )
	var moved = lhs.number( ) - 1 + count
	return std.calendar.Month( moved - __FloorDivide( moved, 12 ) * 12 + 1 )
endoperator

operator +( of R, P )( readonly lhs as std.time.BasicDuration( of R, P ), readonly rhs as std.calendar.Month ) precedence 4 as std.calendar.Month where P.Den = 1 and P.Num % 2629746 = 0 and not __is_float( R )
	return rhs + lhs
endoperator

operator -( of R, P )( readonly lhs as std.calendar.Month, rhs as std.time.BasicDuration( of R, P ) ) precedence 4 as std.calendar.Month where P.Den = 1 and P.Num % 2629746 = 0 and not __is_float( R )
	var count = ( rhs.count( ) as Int64 ) * ( P.Num / 2629746 )
	var moved = lhs.number( ) - 1 - count
	return std.calendar.Month( moved - __FloorDivide( moved, 12 ) * 12 + 1 )
endoperator

operator -( readonly lhs as std.calendar.Month, readonly rhs as std.calendar.Month ) precedence 4 as std.time.Months
	var between = lhs.number( ) - rhs.number( )
	if between < 0 then
		between = between + 12
	endif
	return std.time.Months( between )
endoperator

operator +( of R, P )( readonly lhs as std.calendar.Weekday, rhs as std.time.BasicDuration( of R, P ) ) precedence 4 as std.calendar.Weekday where P.Den = 1 and P.Num % 86400 = 0 and not __is_float( R )
	var count = ( rhs.count( ) as Int64 ) * ( P.Num / 86400 )
	var moved = lhs.number( ) + count
	return std.calendar.Weekday( moved - __FloorDivide( moved, 7 ) * 7 )
endoperator

operator +( of R, P )( readonly lhs as std.time.BasicDuration( of R, P ), readonly rhs as std.calendar.Weekday ) precedence 4 as std.calendar.Weekday where P.Den = 1 and P.Num % 86400 = 0 and not __is_float( R )
	return rhs + lhs
endoperator

operator -( of R, P )( readonly lhs as std.calendar.Weekday, rhs as std.time.BasicDuration( of R, P ) ) precedence 4 as std.calendar.Weekday where P.Den = 1 and P.Num % 86400 = 0 and not __is_float( R )
	var count = ( rhs.count( ) as Int64 ) * ( P.Num / 86400 )
	var moved = lhs.number( ) - count
	return std.calendar.Weekday( moved - __FloorDivide( moved, 7 ) * 7 )
endoperator

operator -( readonly lhs as std.calendar.Weekday, readonly rhs as std.calendar.Weekday ) precedence 4 as std.time.Days
	var between = lhs.number( ) - rhs.number( )
	if between < 0 then
		between = between + 7
	endif
	return std.time.Days( between )
endoperator

operator =( readonly lhs as std.calendar.Day, readonly rhs as std.calendar.Day ) precedence 10 as Boolean
	return lhs.number( ) = rhs.number( )
endoperator

operator <>( readonly lhs as std.calendar.Day, readonly rhs as std.calendar.Day ) precedence 10 as Boolean
	return lhs.number( ) <> rhs.number( )
endoperator

operator <( readonly lhs as std.calendar.Day, readonly rhs as std.calendar.Day ) precedence 10 as Boolean
	return lhs.number( ) < rhs.number( )
endoperator

operator <=( readonly lhs as std.calendar.Day, readonly rhs as std.calendar.Day ) precedence 10 as Boolean
	return lhs.number( ) <= rhs.number( )
endoperator

operator >( readonly lhs as std.calendar.Day, readonly rhs as std.calendar.Day ) precedence 10 as Boolean
	return lhs.number( ) > rhs.number( )
endoperator

operator >=( readonly lhs as std.calendar.Day, readonly rhs as std.calendar.Day ) precedence 10 as Boolean
	return lhs.number( ) >= rhs.number( )
endoperator

operator =( readonly lhs as std.calendar.Month, readonly rhs as std.calendar.Month ) precedence 10 as Boolean
	return lhs.number( ) = rhs.number( )
endoperator

operator <>( readonly lhs as std.calendar.Month, readonly rhs as std.calendar.Month ) precedence 10 as Boolean
	return lhs.number( ) <> rhs.number( )
endoperator

operator <( readonly lhs as std.calendar.Month, readonly rhs as std.calendar.Month ) precedence 10 as Boolean
	return lhs.number( ) < rhs.number( )
endoperator

operator <=( readonly lhs as std.calendar.Month, readonly rhs as std.calendar.Month ) precedence 10 as Boolean
	return lhs.number( ) <= rhs.number( )
endoperator

operator >( readonly lhs as std.calendar.Month, readonly rhs as std.calendar.Month ) precedence 10 as Boolean
	return lhs.number( ) > rhs.number( )
endoperator

operator >=( readonly lhs as std.calendar.Month, readonly rhs as std.calendar.Month ) precedence 10 as Boolean
	return lhs.number( ) >= rhs.number( )
endoperator

operator =( readonly lhs as std.calendar.Year, readonly rhs as std.calendar.Year ) precedence 10 as Boolean
	return lhs.number( ) = rhs.number( )
endoperator

operator <>( readonly lhs as std.calendar.Year, readonly rhs as std.calendar.Year ) precedence 10 as Boolean
	return lhs.number( ) <> rhs.number( )
endoperator

operator <( readonly lhs as std.calendar.Year, readonly rhs as std.calendar.Year ) precedence 10 as Boolean
	return lhs.number( ) < rhs.number( )
endoperator

operator <=( readonly lhs as std.calendar.Year, readonly rhs as std.calendar.Year ) precedence 10 as Boolean
	return lhs.number( ) <= rhs.number( )
endoperator

operator >( readonly lhs as std.calendar.Year, readonly rhs as std.calendar.Year ) precedence 10 as Boolean
	return lhs.number( ) > rhs.number( )
endoperator

operator >=( readonly lhs as std.calendar.Year, readonly rhs as std.calendar.Year ) precedence 10 as Boolean
	return lhs.number( ) >= rhs.number( )
endoperator

operator =( readonly lhs as std.calendar.YearMonth, readonly rhs as std.calendar.YearMonth ) precedence 10 as Boolean
	return ( lhs.year( ).number( ) * 256 + lhs.month( ).number( ) ) = ( rhs.year( ).number( ) * 256 + rhs.month( ).number( ) )
endoperator

operator <>( readonly lhs as std.calendar.YearMonth, readonly rhs as std.calendar.YearMonth ) precedence 10 as Boolean
	return ( lhs.year( ).number( ) * 256 + lhs.month( ).number( ) ) <> ( rhs.year( ).number( ) * 256 + rhs.month( ).number( ) )
endoperator

operator <( readonly lhs as std.calendar.YearMonth, readonly rhs as std.calendar.YearMonth ) precedence 10 as Boolean
	return ( lhs.year( ).number( ) * 256 + lhs.month( ).number( ) ) < ( rhs.year( ).number( ) * 256 + rhs.month( ).number( ) )
endoperator

operator <=( readonly lhs as std.calendar.YearMonth, readonly rhs as std.calendar.YearMonth ) precedence 10 as Boolean
	return ( lhs.year( ).number( ) * 256 + lhs.month( ).number( ) ) <= ( rhs.year( ).number( ) * 256 + rhs.month( ).number( ) )
endoperator

operator >( readonly lhs as std.calendar.YearMonth, readonly rhs as std.calendar.YearMonth ) precedence 10 as Boolean
	return ( lhs.year( ).number( ) * 256 + lhs.month( ).number( ) ) > ( rhs.year( ).number( ) * 256 + rhs.month( ).number( ) )
endoperator

operator >=( readonly lhs as std.calendar.YearMonth, readonly rhs as std.calendar.YearMonth ) precedence 10 as Boolean
	return ( lhs.year( ).number( ) * 256 + lhs.month( ).number( ) ) >= ( rhs.year( ).number( ) * 256 + rhs.month( ).number( ) )
endoperator

operator =( readonly lhs as std.calendar.YearMonthDay, readonly rhs as std.calendar.YearMonthDay ) precedence 10 as Boolean
	return ( ( lhs.year( ).number( ) * 256 + lhs.month( ).number( ) ) * 256 + lhs.day( ).number( ) ) = ( ( rhs.year( ).number( ) * 256 + rhs.month( ).number( ) ) * 256 + rhs.day( ).number( ) )
endoperator

operator <>( readonly lhs as std.calendar.YearMonthDay, readonly rhs as std.calendar.YearMonthDay ) precedence 10 as Boolean
	return ( ( lhs.year( ).number( ) * 256 + lhs.month( ).number( ) ) * 256 + lhs.day( ).number( ) ) <> ( ( rhs.year( ).number( ) * 256 + rhs.month( ).number( ) ) * 256 + rhs.day( ).number( ) )
endoperator

operator <( readonly lhs as std.calendar.YearMonthDay, readonly rhs as std.calendar.YearMonthDay ) precedence 10 as Boolean
	return ( ( lhs.year( ).number( ) * 256 + lhs.month( ).number( ) ) * 256 + lhs.day( ).number( ) ) < ( ( rhs.year( ).number( ) * 256 + rhs.month( ).number( ) ) * 256 + rhs.day( ).number( ) )
endoperator

operator <=( readonly lhs as std.calendar.YearMonthDay, readonly rhs as std.calendar.YearMonthDay ) precedence 10 as Boolean
	return ( ( lhs.year( ).number( ) * 256 + lhs.month( ).number( ) ) * 256 + lhs.day( ).number( ) ) <= ( ( rhs.year( ).number( ) * 256 + rhs.month( ).number( ) ) * 256 + rhs.day( ).number( ) )
endoperator

operator >( readonly lhs as std.calendar.YearMonthDay, readonly rhs as std.calendar.YearMonthDay ) precedence 10 as Boolean
	return ( ( lhs.year( ).number( ) * 256 + lhs.month( ).number( ) ) * 256 + lhs.day( ).number( ) ) > ( ( rhs.year( ).number( ) * 256 + rhs.month( ).number( ) ) * 256 + rhs.day( ).number( ) )
endoperator

operator >=( readonly lhs as std.calendar.YearMonthDay, readonly rhs as std.calendar.YearMonthDay ) precedence 10 as Boolean
	return ( ( lhs.year( ).number( ) * 256 + lhs.month( ).number( ) ) * 256 + lhs.day( ).number( ) ) >= ( ( rhs.year( ).number( ) * 256 + rhs.month( ).number( ) ) * 256 + rhs.day( ).number( ) )
endoperator

operator =( readonly lhs as std.calendar.MonthDay, readonly rhs as std.calendar.MonthDay ) precedence 10 as Boolean
	return ( lhs.month( ).number( ) * 256 + lhs.day( ).number( ) ) = ( rhs.month( ).number( ) * 256 + rhs.day( ).number( ) )
endoperator

operator <>( readonly lhs as std.calendar.MonthDay, readonly rhs as std.calendar.MonthDay ) precedence 10 as Boolean
	return ( lhs.month( ).number( ) * 256 + lhs.day( ).number( ) ) <> ( rhs.month( ).number( ) * 256 + rhs.day( ).number( ) )
endoperator

operator <( readonly lhs as std.calendar.MonthDay, readonly rhs as std.calendar.MonthDay ) precedence 10 as Boolean
	return ( lhs.month( ).number( ) * 256 + lhs.day( ).number( ) ) < ( rhs.month( ).number( ) * 256 + rhs.day( ).number( ) )
endoperator

operator <=( readonly lhs as std.calendar.MonthDay, readonly rhs as std.calendar.MonthDay ) precedence 10 as Boolean
	return ( lhs.month( ).number( ) * 256 + lhs.day( ).number( ) ) <= ( rhs.month( ).number( ) * 256 + rhs.day( ).number( ) )
endoperator

operator >( readonly lhs as std.calendar.MonthDay, readonly rhs as std.calendar.MonthDay ) precedence 10 as Boolean
	return ( lhs.month( ).number( ) * 256 + lhs.day( ).number( ) ) > ( rhs.month( ).number( ) * 256 + rhs.day( ).number( ) )
endoperator

operator >=( readonly lhs as std.calendar.MonthDay, readonly rhs as std.calendar.MonthDay ) precedence 10 as Boolean
	return ( lhs.month( ).number( ) * 256 + lhs.day( ).number( ) ) >= ( rhs.month( ).number( ) * 256 + rhs.day( ).number( ) )
endoperator

operator =( readonly lhs as std.calendar.MonthDayLast, readonly rhs as std.calendar.MonthDayLast ) precedence 10 as Boolean
	return lhs.month( ).number( ) = rhs.month( ).number( )
endoperator

operator <>( readonly lhs as std.calendar.MonthDayLast, readonly rhs as std.calendar.MonthDayLast ) precedence 10 as Boolean
	return lhs.month( ).number( ) <> rhs.month( ).number( )
endoperator

operator <( readonly lhs as std.calendar.MonthDayLast, readonly rhs as std.calendar.MonthDayLast ) precedence 10 as Boolean
	return lhs.month( ).number( ) < rhs.month( ).number( )
endoperator

operator <=( readonly lhs as std.calendar.MonthDayLast, readonly rhs as std.calendar.MonthDayLast ) precedence 10 as Boolean
	return lhs.month( ).number( ) <= rhs.month( ).number( )
endoperator

operator >( readonly lhs as std.calendar.MonthDayLast, readonly rhs as std.calendar.MonthDayLast ) precedence 10 as Boolean
	return lhs.month( ).number( ) > rhs.month( ).number( )
endoperator

operator >=( readonly lhs as std.calendar.MonthDayLast, readonly rhs as std.calendar.MonthDayLast ) precedence 10 as Boolean
	return lhs.month( ).number( ) >= rhs.month( ).number( )
endoperator

operator =( readonly lhs as std.calendar.YearMonthDayLast, readonly rhs as std.calendar.YearMonthDayLast ) precedence 10 as Boolean
	return ( lhs.year( ).number( ) * 256 + lhs.month( ).number( ) ) = ( rhs.year( ).number( ) * 256 + rhs.month( ).number( ) )
endoperator

operator <>( readonly lhs as std.calendar.YearMonthDayLast, readonly rhs as std.calendar.YearMonthDayLast ) precedence 10 as Boolean
	return ( lhs.year( ).number( ) * 256 + lhs.month( ).number( ) ) <> ( rhs.year( ).number( ) * 256 + rhs.month( ).number( ) )
endoperator

operator <( readonly lhs as std.calendar.YearMonthDayLast, readonly rhs as std.calendar.YearMonthDayLast ) precedence 10 as Boolean
	return ( lhs.year( ).number( ) * 256 + lhs.month( ).number( ) ) < ( rhs.year( ).number( ) * 256 + rhs.month( ).number( ) )
endoperator

operator <=( readonly lhs as std.calendar.YearMonthDayLast, readonly rhs as std.calendar.YearMonthDayLast ) precedence 10 as Boolean
	return ( lhs.year( ).number( ) * 256 + lhs.month( ).number( ) ) <= ( rhs.year( ).number( ) * 256 + rhs.month( ).number( ) )
endoperator

operator >( readonly lhs as std.calendar.YearMonthDayLast, readonly rhs as std.calendar.YearMonthDayLast ) precedence 10 as Boolean
	return ( lhs.year( ).number( ) * 256 + lhs.month( ).number( ) ) > ( rhs.year( ).number( ) * 256 + rhs.month( ).number( ) )
endoperator

operator >=( readonly lhs as std.calendar.YearMonthDayLast, readonly rhs as std.calendar.YearMonthDayLast ) precedence 10 as Boolean
	return ( lhs.year( ).number( ) * 256 + lhs.month( ).number( ) ) >= ( rhs.year( ).number( ) * 256 + rhs.month( ).number( ) )
endoperator

operator =( readonly lhs as std.calendar.Weekday, readonly rhs as std.calendar.Weekday ) precedence 10 as Boolean
	return lhs.number( ) = rhs.number( )
endoperator

operator <>( readonly lhs as std.calendar.Weekday, readonly rhs as std.calendar.Weekday ) precedence 10 as Boolean
	return not ( lhs = rhs )
endoperator

operator =( readonly lhs as std.calendar.WeekdayIndexed, readonly rhs as std.calendar.WeekdayIndexed ) precedence 10 as Boolean
	return lhs.weekday( ) = rhs.weekday( ) and lhs.index( ) = rhs.index( )
endoperator

operator <>( readonly lhs as std.calendar.WeekdayIndexed, readonly rhs as std.calendar.WeekdayIndexed ) precedence 10 as Boolean
	return not ( lhs = rhs )
endoperator

operator =( readonly lhs as std.calendar.WeekdayLast, readonly rhs as std.calendar.WeekdayLast ) precedence 10 as Boolean
	return lhs.weekday( ) = rhs.weekday( )
endoperator

operator <>( readonly lhs as std.calendar.WeekdayLast, readonly rhs as std.calendar.WeekdayLast ) precedence 10 as Boolean
	return not ( lhs = rhs )
endoperator

operator =( readonly lhs as std.calendar.MonthWeekday, readonly rhs as std.calendar.MonthWeekday ) precedence 10 as Boolean
	return lhs.month( ) = rhs.month( ) and lhs.weekday( ) = rhs.weekday( )
endoperator

operator <>( readonly lhs as std.calendar.MonthWeekday, readonly rhs as std.calendar.MonthWeekday ) precedence 10 as Boolean
	return not ( lhs = rhs )
endoperator

operator =( readonly lhs as std.calendar.MonthWeekdayLast, readonly rhs as std.calendar.MonthWeekdayLast ) precedence 10 as Boolean
	return lhs.month( ) = rhs.month( ) and lhs.weekday( ) = rhs.weekday( )
endoperator

operator <>( readonly lhs as std.calendar.MonthWeekdayLast, readonly rhs as std.calendar.MonthWeekdayLast ) precedence 10 as Boolean
	return not ( lhs = rhs )
endoperator

operator =( readonly lhs as std.calendar.YearMonthWeekday, readonly rhs as std.calendar.YearMonthWeekday ) precedence 10 as Boolean
	return lhs.year( ) = rhs.year( ) and lhs.month( ) = rhs.month( ) and lhs.weekday( ) = rhs.weekday( )
endoperator

operator <>( readonly lhs as std.calendar.YearMonthWeekday, readonly rhs as std.calendar.YearMonthWeekday ) precedence 10 as Boolean
	return not ( lhs = rhs )
endoperator

operator =( readonly lhs as std.calendar.YearMonthWeekdayLast, readonly rhs as std.calendar.YearMonthWeekdayLast ) precedence 10 as Boolean
	return lhs.year( ) = rhs.year( ) and lhs.month( ) = rhs.month( ) and lhs.weekday( ) = rhs.weekday( )
endoperator

operator <>( readonly lhs as std.calendar.YearMonthWeekdayLast, readonly rhs as std.calendar.YearMonthWeekdayLast ) precedence 10 as Boolean
	return not ( lhs = rhs )
endoperator

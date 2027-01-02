' import std.time: lengths of time, clocks, times, and waiting.  The design is
' that of C++'s std::chrono, which came from Howard Hinnant's date library

import std.task_runtime

unsafe function __TimeNow( ) as Int64 where std.target.os = "linux"
	return std.platform.linux.monotonic_nanos( )
endfunction

unsafe function __TimeNow( ) as Int64 where std.target.os = "macos"
	return std.platform.macos.monotonic_nanos( )
endfunction

unsafe function __TimeNow( ) as Int64 where std.target.os = "windows"
	return std.platform.windows.monotonic_nanos( )
endfunction

unsafe function __SystemTimeNow( ) as Int64 where std.target.os = "linux"
	return std.platform.linux.realtime_nanos( )
endfunction

unsafe function __SystemTimeNow( ) as Int64 where std.target.os = "windows"
	return std.platform.windows.realtime_nanos( )
endfunction

' The others are POSIX systems whose CLOCK_REALTIME is that of macOS
unsafe function __SystemTimeNow( ) as Int64 where std.target.os <> "linux" and std.target.os <> "windows"
	return std.platform.macos.realtime_nanos( )
endfunction

' The leap seconds that UtcClock counts: those announced when this was written,
' and later ones that the system's leap-seconds.list has.  They are read once,
' and kept until the program ends
declare function __LeapList intrinsic "global_slot" ( ) as Handle

class __LeapTable
	' When each is, in seconds since 1970 without leap seconds: just before it
	var times = { 78796800, 94694400, 126230400, 157766400, 189302400, 220924800, 252460800, 283996800, 315532800, 362793600, 394329600, 425865600, 489024000, 567993600, 631152000, 662688000, 709948800, 741484800, 773020800, 820454400, 867715200, 915148800, 1136073600, 1230768000, 1341100800, 1435708800, 1483228800 } as Int64[]
	' 1, or -1 for a second that is left out, which has never been
	var values as Int64[]

	function __LeapTable( )
		for n = 0 to times.size( )
			values.append( 1 )
		next
	endfunction

	' Adds the later ones of a file whose lines have seconds since 1900, and
	' how far TAI is ahead from then on
	unsafe function __Read( file as std.io.File mutable )
		var ahead = 0
		while not file.at_end( )
			var line = file.read_line( ).code_units( )
			var at = 0
			while at < line.size( ) and ( line[at] = 32 as Char8 or line[at] = 9 as Char8 )
				at = at + 1
			wend
			var time = 0
			var first = std.numeric.from_chars( line, time, at )
			if not first.ok( ) then
				continue
			endif
			at = at + first.count
			while at < line.size( ) and ( line[at] = 32 as Char8 or line[at] = 9 as Char8 )
				at = at + 1
			wend
			var now_ahead = 0
			if not std.numeric.from_chars( line, now_ahead, at ).ok( ) then
				continue
			endif
			' From 1900 to 1970
			time = time - 2208988800
			var value = now_ahead - ahead
			ahead = now_ahead
			if time > times[times.size( ) - 1] and ( value = 1 or value = -1 ) then
				times.append( time )
				values.append( value )
			endif
		wend
	endfunction
endclass

unsafe function __LoadLeaps( ) as __LeapTable
	var result = __LeapTable( )
	var directories = { "/usr/share/zoneinfo", "/usr/lib/zoneinfo", "/usr/share/lib/zoneinfo" }
	var chosen = ""
	if std.platform.posix.environment( "TZDIR", chosen ) then
		directories.insert( 0, chosen )
	endif
	foreach directory in directories
		try
			var file = std.io.File( directory + "/leap-seconds.list", "r" )
			try
				result.__Read( file )
			catch( e as std.fs.FileSystemError )
				' What was read before stays
				_ = e
			endtry
			break
		catch( e as std.fs.FileSystemError )
			_ = e
		endtry
	next
	return result
endfunction

' Where the table is
unsafe function __Leaps( ) as Handle
	var head = __LeapList( )
	var first = __ListFirst( head )
	if std.is_null( first ) then
		var node = __ListNode( __LoadLeaps( ) )
		if not __ListPush( head, node, first ) then
			' Another thread read them first
			__ListDiscard( __LeapTable, node )
		endif
	endif
	return __ListValue( __ListFirst( head ) )
endfunction

' How many leap seconds there were at a time that does not count them
unsafe function __LeapSecondsAt( time as Int64 ) as Int64
	var leaps = __BorrowAt( __LeapTable, __Leaps( ), 1 )
	var result = 0
	for n = 0 to leaps[0].times.size( )
		if time < leaps[0].times[n] then
			break
		endif
		result = result + leaps[0].values[n]
	next
	return result
endfunction

' The same for a time that counts them.  is_leap is 1 during a leap second,
' which is then one of them, and otherwise 0
unsafe function __LeapSecondsOfUtc( time as Int64, is_leap as Int64 mutable ) as Int64
	var leaps = __BorrowAt( __LeapTable, __Leaps( ), 1 )
	var result = 0
	is_leap = 0
	for n = 0 to leaps[0].times.size( )
		var value = leaps[0].values[n]
		var start = leaps[0].times[n] + result
		if value < 0 then
			start = start + value
		endif
		if time < start then
			break
		endif
		result = result + value
		is_leap = 0
		if value > 0 and time = start then
			is_leap = 1
		endif
	next
	return result
endfunction

' The leap second at an index: what it adds, or 0 past the last
unsafe function __LeapSecondAt( index as Int64, time as Int64 mutable ) as Int64
	var leaps = __BorrowAt( __LeapTable, __Leaps( ), 1 )
	if index < 0 or index >= leaps[0].times.size( ) then
		return 0
	endif
	time = leaps[0].times[index]
	return leaps[0].values[index]
endfunction
' Part of tasks, as other tasks can use the thread of one that sleeps

' Whether every length of time in units of P, counted with an R, can be counted
' with a Rep in units of Period
function __LosesNothing( R as Type const, P as Type const, Rep as Type const, Period as Type const ) as Boolean
	if __is_float( Rep ) then
		return true
	endif
	return not __is_float( R ) and Period.Num / std.math.gcd( P.Num, Period.Num ) = 1 and P.Den / std.math.gcd( P.Den, Period.Den ) = 1
endfunction

' A length of time as a T, a BasicDuration
function __CastTime( of R, P )( time as std.time.BasicDuration( of R, P ), T as Type const ) as T
	' More of the small unit for each of the large one, or less, as two numbers
	' whose product can be more than an Int64, as for days of 10 ** -18 seconds
	const more_num = P.Num / std.math.gcd( P.Num, T.Period.Num )
	const more_den = T.Period.Den / std.math.gcd( P.Den, T.Period.Den )
	const less_num = T.Period.Num / std.math.gcd( P.Num, T.Period.Num )
	const less_den = P.Den / std.math.gcd( P.Den, T.Period.Den )
	if __is_float( R ) or __is_float( T.Rep ) then
		return T( ( ( time.count( ) as Float64 ) * ( more_num as Float64 * more_den as Float64 ) / ( less_num as Float64 * less_den as Float64 ) ) as T.Rep )
	endif
	const fits = more_num <= 4611686018427387903 / more_den and less_num <= 4611686018427387903 / less_den
	if not fits then
		return T( ( ( time.count( ) as Int128 ) * ( more_num as Int128 ) * ( more_den as Int128 ) / ( less_num as Int128 ) / ( less_den as Int128 ) ) as T.Rep )
	else
		return __CastWithin( time, T )
	endif
endfunction

' When both products fit.  This is also checked when they do not, without being
' called, so the products wrap instead of being an error
function __CastWithin( of R, P )( time as std.time.BasicDuration( of R, P ), T as Type const ) as T
	const more = ( P.Num / std.math.gcd( P.Num, T.Period.Num ) ).mul_wrapped( T.Period.Den / std.math.gcd( P.Den, T.Period.Den ) )
	const less = ( P.Den / std.math.gcd( P.Den, T.Period.Den ) ).mul_wrapped( T.Period.Num / std.math.gcd( P.Num, T.Period.Num ) )
	if R is T.Rep and more = 1 and less = 1 then
		return T( time.count( ) as T.Rep )
	elseif std.refl.is_valid( std.refl.value( R ) + std.refl.value( T.Rep ) + std.refl.value( Int64 ) ) then
		alias Wide = std.refl.typeof( std.refl.value( R ) + std.refl.value( T.Rep ) + std.refl.value( Int64 ) )
		return T( ( ( time.count( ) as Wide ) * ( more as Wide ) / ( less as Wide ) ) as T.Rep )
	endif
	return T( ( ( time.count( ) as Int128 ) * ( more as Int128 ) / ( less as Int128 ) ) as T.Rep )
endfunction

' Nothing, in the largest unit that both are a whole number of
function __CommonTime( of R1, P1, R2, P2 )( readonly lhs as std.time.BasicDuration( of R1, P1 ), readonly rhs as std.time.BasicDuration( of R2, P2 ) ) as std.time.BasicDuration( of std.refl.typeof( std.refl.value( R1 ) + std.refl.value( R2 ) ), std.Ratio( of std.math.gcd( P1.Num, P2.Num ), std.math.lcm( P1.Den, P2.Den ) ) ) where std.refl.is_valid( std.refl.value( R1 ) + std.refl.value( R2 ) )
	var result as std.time.BasicDuration( of std.refl.typeof( std.refl.value( R1 ) + std.refl.value( R2 ) ), std.Ratio( of std.math.gcd( P1.Num, P2.Num ), std.math.lcm( P1.Den, P2.Den ) ) )
	return result
endfunction

' A length of time counted so that it can be compared to one counted with a U:
' itself, or when one of them is floating point or unsigned and the other is
' not, with a type for both
function __LikeTime( of R, P )( readonly time as std.time.BasicDuration( of R, P ), U as Type const ) as std.time.BasicDuration( of R, P ) where std.refl.is_valid( std.refl.value( R ) + std.refl.value( U ) )
	return time
endfunction

function __LikeTime( of R, P )( time as std.time.BasicDuration( of R, P ), U as Type const ) as std.time.BasicDuration( of Float64, P ) where not std.refl.is_valid( std.refl.value( R ) + std.refl.value( U ) ) and ( __is_float( R ) or __is_float( U ) )
	return std.time.BasicDuration( of Float64, P )( time.count( ) as Float64 )
endfunction

function __LikeTime( of R, P )( time as std.time.BasicDuration( of R, P ), U as Type const ) as std.time.BasicDuration( of Int128, P ) where not std.refl.is_valid( std.refl.value( R ) + std.refl.value( U ) ) and not __is_float( R ) and not __is_float( U )
	return std.time.BasicDuration( of Int128, P )( time.count( ) as Int128 )
endfunction

function __TimeUnit( num as Int64, den as Int64 ) as String
	if num = 1 then
		switch den
		case 1
			return "s"
		case 1000
			return "ms"
		case 1000000
			return "us"
		case 1000000000
			return "ns"
		endswitch
	elseif den = 1 then
		switch num
		case 60
			return "min"
		case 3600
			return "h"
		case 86400
			return "d"
		endswitch
		return "[" + num as String + "]s"
	endif
	return "[" + num as String + "/" + den as String + "]s"
endfunction

function __TimeText( count as Int64 ) as String
	var size = count
	if size < 0 then
		size = size.negate_saturated( )
	endif
	if size >= 1000000000 then
		return __TimeDecimals( count, 1000000000 ) + "s"
	elseif size >= 1000000 then
		return __TimeDecimals( count, 1000000 ) + "ms"
	elseif size >= 1000 then
		return __TimeDecimals( count, 1000 ) + "us"
	endif
	return count as String + "ns"
endfunction

function __TimeDecimals( count as Int64, unit as Int64 ) as String
	var result = ( count / unit ) as String
	var rest = count % unit / ( unit / 1000 )
	if rest < 0 then
		rest = -rest
	endif
	if rest <> 0 then
		var digits = ( rest + 1000 ) as String
		var last = 3
		while rest % 10 = 0
			rest = rest / 10
			last = last - 1
		wend
		result.append( "." )
		for i = 1 to last + 1
			result.append( digits[i] )
		next
	endif
	return result
endfunction

' A date of the Gregorian calendar, whose rules are used for every year
class __Civil
	var year = 0
	var month = 0
	var day = 0
endclass

' Days since 1970-01-01 to a date and back, in constant time: days_from_civil
' and civil_from_days of https://howardhinnant.github.io/date_algorithms.html.
' Their years start in March, so that a leap day is the last day of one, and
' are counted in eras of 400
function __DaysFromCivil( year as Int64, month as Int64, day as Int64 ) as Int64
	var y = year
	var m = month - 3
	if month <= 2 then
		y = year - 1
		m = month + 9
	endif
	var era = __FloorDivide( y, 400 )
	var year_of_era = y - era * 400
	var day_of_year = ( 153 * m + 2 ) / 5 + day - 1
	return era * 146097 + year_of_era * 365 + year_of_era / 4 - year_of_era / 100 + day_of_year - 719468
endfunction

function __DaysInMonth( year as Int64, month as Int64 ) as Int64
	switch month
	case 2
		if year % 4 = 0 and ( year % 100 <> 0 or year % 400 = 0 ) then
			return 29
		endif
		return 28
	case 4, 6, 9, 11
		return 30
	endswitch
	return 31
endfunction

function __CivilFromDays( days as Int64 ) as __Civil
	var z = days + 719468
	var era = __FloorDivide( z, 146097 )
	var day_of_era = z - era * 146097
	var year_of_era = ( day_of_era - day_of_era / 1460 + day_of_era / 36524 - day_of_era / 146096 ) / 365
	var day_of_year = day_of_era - ( 365 * year_of_era + year_of_era / 4 - year_of_era / 100 )
	var m = ( 5 * day_of_year + 2 ) / 153
	var result as __Civil
	result.year = year_of_era + era * 400
	result.day = day_of_year - ( 153 * m + 2 ) / 5 + 1
	result.month = m + 3
	if m >= 10 then
		result.month = m - 9
		result.year = result.year + 1
	endif
	return result
endfunction

function __FloorDivide( a as Int64, b as Int64 ) as Int64
	var result = a / b
	if a % b < 0 then
		return result - 1
	endif
	return result
endfunction

' value with zeros, or fill, before it up to width.  std.format would do, but
' each of its formats is checked while compiling, which is slow for as many as
' there are here
function __Digits( value as Int64, width as Int64, readonly fill as String = "0" ) as String
	var text = value as String
	var result = ""
	for n = text.size( ) to width
		result.append( fill )
	next
	result.append( text )
	return result
endfunction

' A year as text has at least 4 digits
function __YearText( year as Int64 ) as String
	if year < 0 then
		return "-" + __Digits( -year, 4 )
	endif
	return __Digits( year, 4 )
endfunction

' How many decimals show units of num / den seconds exactly, or 6 when none do
function __SecondDecimals( num as Int64, den as Int64 ) as Int64
	var left = den / std.math.gcd( num, den )
	var decimals = 0
	while left > 1
		if decimals = 18 then
			return 6
		endif
		left = left / std.math.gcd( left, 10 )
		decimals = decimals + 1
		if left > 1 and std.math.gcd( left, 10 ) = 1 then
			return 6
		endif
	wend
	return decimals
endfunction

' How many zeros a power of 10 has
function __ZerosOf( power as Int64 ) as Int64
	var left = power
	var result = 0
	while left > 1
		left = left / 10
		result = result + 1
	wend
	return result
endfunction

' 10 to the power of those decimals
function __SecondParts( num as Int64, den as Int64 ) as Int64
	var result = 1
	for n = 0 to __SecondDecimals( num, den )
		result = result * 10
	next
	return result
endfunction

' ----------------------------------------------------------------------------
' Patterns, which are those of C++'s chrono: % and a letter each
' ----------------------------------------------------------------------------

function __MonthName( month as Int64 ) as String
	switch month
	case 1
		return "January"
	case 2
		return "February"
	case 3
		return "March"
	case 4
		return "April"
	case 5
		return "May"
	case 6
		return "June"
	case 7
		return "July"
	case 8
		return "August"
	case 9
		return "September"
	case 10
		return "October"
	case 11
		return "November"
	case 12
		return "December"
	default
		precondition_violation( "month is not from 1 to 12" )
		return ""
	endswitch
endfunction

' 0 to 6 from Sunday
function __WeekdayName( weekday as Int64 ) as String
	switch weekday
	case 0
		return "Sunday"
	case 1
		return "Monday"
	case 2
		return "Tuesday"
	case 3
		return "Wednesday"
	case 4
		return "Thursday"
	case 5
		return "Friday"
	case 6
		return "Saturday"
	default
		precondition_violation( "weekday is not valid" )
		return ""
	endswitch
endfunction

' Its first three letters
function __ShortName( readonly name as String ) as String
	return String( name.code_units( ).slice( 0, 3 ) )
endfunction

' 0 to 6 from Sunday.  1970-01-01 was a Thursday
function __WeekdayOf( days as Int64 ) as Int64
	return days + 4 - __FloorDivide( days + 4, 7 ) * 7
endfunction

' The Monday that week 1 of a year starts on in ISO 8601: that of the week with
' 4 January in it
function __IsoYearStart( year as Int64 ) as Int64
	var fourth = __DaysFromCivil( year, 1, 4 )
	return fourth - ( __WeekdayOf( fourth ) + 6 ) % 7
endfunction

' The year that a day's week is of in ISO 8601, which is that of its Thursday
function __IsoYear( days as Int64 ) as Int64
	return __CivilFromDays( days - ( __WeekdayOf( days ) + 6 ) % 7 + 3 ).year
endfunction

' What a pattern can show.  Those of a type that has no such part are not used
class __TimeFields
	var year = 0
	var month = 0
	var day = 0
	' From Sunday, and from 1970, when has_days: the date is one that exists
	var weekday = -1
	var days = 0
	var has_days = false

	' A - goes before the first part of a negative length of time
	var negative = false
	var hours = 0
	var minutes = 0
	var seconds = 0
	' With the point, or ""
	var decimals = ""
	' Of a length of time, for %Q, %q and %j
	var count = ""
	var unit = ""
	var whole_days = -1
	' Of the time zone: seconds ahead of UTC, and its name
	var offset = 0
	var zone = "UTC"

	' A date that exists
	function set_days( since as Int64 )
		var date = __CivilFromDays( since )
		year = date.year
		month = date.month
		day = date.day
		days = since
		weekday = __WeekdayOf( since )
		has_days = true
	endfunction

	' 0 for 1 January
	function day_of_year( ) as Int64
		if not has_days then
			precondition_violation( "time has no date" )
		endif
		return days - __DaysFromCivil( year, 1, 1 )
	endfunction

	' A - the first time that it is asked for
	function sign( ) as String
		if negative then
			negative = false
			return "-"
		endif
		return ""
	endfunction

	' hours as 1 to 12
	function half_day_hour( ) as Int64
		if hours % 12 = 0 then
			return 12
		endif
		return hours % 12
	endfunction
endclass

' The text of a pattern as it is made.  What fits is gathered here, so that the
' String is made once
class __ShownText
	private var units as Byte[const 64]
	private var used = 0
	private var result = ""

	function add( unit as Int64 )
		if used = 64 then
			flush( )
		endif
		units[used] = UInt8.from_wrapped( unit ) as Byte
		used = used + 1
	endfunction

	function add_bytes( readonly bytes as View( of Byte[] ) )
		if bytes.size( ) > 64 - used then
			flush( )
			if bytes.size( ) > 64 then
				result.__AppendUtf8( bytes )
				return
			endif
		endif
		for n = 0 to bytes.size( )
			units[used + n] = bytes[n]
		next
		used = used + bytes.size( )
	endfunction

	function add_text( readonly text as String )
		add_bytes( std.as_bytes( text ) )
	endfunction

	' A number with at least two digits
	function add_digits( value as Int64 )
		if value >= 0 and value < 100 then
			add( 48 + value / 10 )
			add( 48 + value % 10 )
			return
		endif
		if value < 10 then
			add( 48 )
		endif
		var text = value as String
		add_text( text )
	endfunction

	function finish( ) as String
		flush( )
		return result
	endfunction

	private function flush( )
		if used > 0 then
			result.__AppendUtf8( units.view( 0, used ) )
			used = 0
		endif
	endfunction
endclass

' A pattern that is known to be one, with each % and its letter replaced
function __ShowTime( fields as __TimeFields mutable, readonly pattern as String ) as String
	var units = std.as_bytes( pattern )
	var result = __ShownText( )
	var at = 0
	while at < units.size( )
		var start = at
		while at < units.size( ) and ( units[at] as UInt8 ) <> 37u8
			at = at + 1
		wend
		if at > start then
			result.add_bytes( units.view( start, at - start ) )
		endif
		if at >= units.size( ) then
			return result.finish( )
		endif
		at = at + 1
		var letter = units[at] as UInt8 as Int64
		var modified = letter = 69 or letter = 79
		if modified then
			at = at + 1
			letter = units[at] as UInt8 as Int64
		endif
		at = at + 1
		__AddPart( result, fields, letter, modified )
	wend
	return result.finish( )
endfunction

' Adds what a letter shows.  The usual ones are added without making other text
function __AddPart( result as __ShownText mutable, fields as __TimeFields mutable, letter as Int64, modified as Boolean )
	switch letter
	case 100  ' d
		result.add_digits( fields.day )
	case 109  ' m
		result.add_digits( fields.month )
	case 70  ' F
		result.add_text( __YearText( fields.year ) )
		result.add( 45 )
		result.add_digits( fields.month )
		result.add( 45 )
		result.add_digits( fields.day )
	case 72  ' H
		result.add_text( fields.sign( ) )
		result.add_digits( fields.hours )
	case 77  ' M
		result.add_text( fields.sign( ) )
		result.add_digits( fields.minutes )
	case 88, 84  ' X T
		result.add_text( fields.sign( ) )
		result.add_digits( fields.hours )
		result.add( 58 )
		result.add_digits( fields.minutes )
		result.add( 58 )
		result.add_digits( fields.seconds )
		if letter = 84 then
			result.add_text( fields.decimals )
		endif
	case 97  ' a
		__AddShortName( result, __WeekdayName( fields.weekday ) )
	case 98, 104  ' b h
		__AddShortName( result, __MonthName( fields.month ) )
	case 89  ' Y
		if fields.year >= 1000 and fields.year <= 9999 then
			result.add_digits( fields.year / 100 )
			result.add_digits( fields.year % 100 )
		elseif fields.year >= 1000 then
			var text = fields.year as String
			result.add_text( text )
		else
			result.add_text( __YearText( fields.year ) )
		endif
	case 83  ' S
		result.add_text( fields.sign( ) )
		result.add_digits( fields.seconds )
		result.add_text( fields.decimals )
	case 122  ' z
		var minutes = std.math.abs( fields.offset ) / 60
		if fields.offset < 0 then
			result.add( 45 )
		else
			result.add( 43 )
		endif
		result.add_digits( minutes / 60 )
		if modified then
			result.add( 58 )
		endif
		result.add_digits( minutes % 60 )
	default
		result.add_text( __ShowPart( fields, letter, modified ) )
	endswitch
endfunction

' Adds the first three letters of a name, which are ASCII
function __AddShortName( result as __ShownText mutable, readonly name as String )
	result.add_bytes( std.as_bytes( name ).view( 0, 3 ) )
endfunction

' Whether each % of a pattern is followed by a letter that letters has.  It is
' what most patterns are, and is found without making anything.  False leaves it
' to std.__PatternProblem to say whether the pattern is one, such as with %Ey
function __IsPlainPattern( readonly pattern as String, readonly letters as String ) as Boolean
	readonly var every = "aAbBcCdDeFgGhHIjmMnpqQrRStTuUVwWxXyYzZ%"
	var known = std.as_bytes( every )
	var shown = std.as_bytes( letters )
	var units = std.as_bytes( pattern )
	var at = 0
	while at < units.size( )
		if ( units[at] as UInt8 ) <> 37u8 then
			at = at + 1
			continue
		endif
		if at + 1 >= units.size( ) then
			return false
		endif
		var letter = units[at + 1] as UInt8
		if not __HasByte( known, letter ) then
			return false
		endif
		' n, t and % show themselves
		if letters <> "*" and letter <> 110u8 and letter <> 116u8 and letter <> 37u8 and not __HasByte( shown, letter ) then
			return false
		endif
		at = at + 2
	wend
	return true
endfunction

function __HasByte( readonly bytes as View( of Byte[] ), unit as UInt8 ) as Boolean
	for n = 0 to bytes.size( )
		if ( bytes[n] as UInt8 ) = unit then
			return true
		endif
	next
	return false
endfunction

function __ShowPart( fields as __TimeFields mutable, letter as Int64, modified as Boolean ) as String
	switch letter
	case 97  ' a
		return __ShortName( __WeekdayName( fields.weekday ) )
	case 65  ' A
		return __WeekdayName( fields.weekday )
	case 98, 104  ' b h
		return __ShortName( __MonthName( fields.month ) )
	case 66  ' B
		return __MonthName( fields.month )
	case 99  ' c
		return __ShortName( __WeekdayName( fields.weekday ) ) + " " + __ShortName( __MonthName( fields.month ) ) + " " + __Digits( fields.day, 2, " " ) + " " + __ShowPart( fields, 88, false ) + " " + __YearText( fields.year )
	case 67  ' C
		var century = __FloorDivide( fields.year, 100 )
		if century < 0 then
			return "-" + __Digits( -century, 2 )
		endif
		return __Digits( century, 2 )
	case 100  ' d
		return __Digits( fields.day, 2 )
	case 68, 120  ' D x
		return __Digits( fields.month, 2 ) + "/" + __Digits( fields.day, 2 ) + "/" + __Digits( std.math.abs( fields.year ) % 100, 2 )
	case 101  ' e
		return __Digits( fields.day, 2, " " )
	case 70  ' F
		return __YearText( fields.year ) + "-" + __Digits( fields.month, 2 ) + "-" + __Digits( fields.day, 2 )
	case 103  ' g
		return __Digits( std.math.abs( __ShownIsoYear( fields ) ) % 100, 2 )
	case 71  ' G
		return __YearText( __ShownIsoYear( fields ) )
	case 72  ' H
		return fields.sign( ) + __Digits( fields.hours, 2 )
	case 73  ' I
		return fields.sign( ) + __Digits( fields.half_day_hour( ), 2 )
	case 106  ' j
		if fields.whole_days >= 0 then
			return fields.sign( ) + fields.whole_days as String
		endif
		return __Digits( fields.day_of_year( ) + 1, 3 )
	case 109  ' m
		return __Digits( fields.month, 2 )
	case 77  ' M
		return fields.sign( ) + __Digits( fields.minutes, 2 )
	case 110  ' n
		return "\n"
	case 112  ' p
		if fields.hours % 24 >= 12 then
			return "PM"
		endif
		return "AM"
	case 113  ' q
		return fields.unit
	case 81  ' Q
		return fields.sign( ) + fields.count
	case 114  ' r
		return fields.sign( ) + __Digits( fields.half_day_hour( ), 2 ) + ":" + __Digits( fields.minutes, 2 ) + ":" + __Digits( fields.seconds, 2 ) + " " + __ShowPart( fields, 112, false )
	case 82  ' R
		return fields.sign( ) + __Digits( fields.hours, 2 ) + ":" + __Digits( fields.minutes, 2 )
	case 83  ' S
		return fields.sign( ) + __Digits( fields.seconds, 2 ) + fields.decimals as String
	case 116  ' t
		return "\t"
	case 84  ' T
		return __ShowPart( fields, 88, false ) + fields.decimals
	case 117  ' u
		if fields.weekday = 0 then
			return "7"
		endif
		return __ShowPart( fields, 119, false )
	case 85  ' U
		return __Digits( ( fields.day_of_year( ) + 7 - fields.weekday ) / 7, 2 )
	case 86  ' V
		return __Digits( ( fields.days - __IsoYearStart( __ShownIsoYear( fields ) ) ) / 7 + 1, 2 )
	case 119  ' w
		if fields.weekday < 0 or fields.weekday > 6 then
			precondition_violation( "weekday is not valid" )
		endif
		return fields.weekday as String
	case 87  ' W
		return __Digits( ( fields.day_of_year( ) + 7 - ( fields.weekday + 6 ) % 7 ) / 7, 2 )
	case 88  ' X
		return fields.sign( ) + __Digits( fields.hours, 2 ) + ":" + __Digits( fields.minutes, 2 ) + ":" + __Digits( fields.seconds, 2 )
	case 121  ' y
		return __Digits( std.math.abs( fields.year ) % 100, 2 )
	case 89  ' Y
		return __YearText( fields.year )
	case 122  ' z
		var minutes = std.math.abs( fields.offset ) / 60
		var text = "+"
		if fields.offset < 0 then
			text = "-"
		endif
		text.append( __Digits( minutes / 60, 2 ) )
		if modified then
			text.append( ":" )
		endif
		text.append( __Digits( minutes % 60, 2 ) )
		return text
	case 90  ' Z
		return fields.zone
	endswitch
	return "%"
endfunction

function __ShownIsoYear( readonly fields as __TimeFields ) as Int64
	if not fields.has_days then
		precondition_violation( "time has no date" )
	endif
	return __IsoYear( fields.days )
endfunction

' Checks a pattern, then shows fields with it
function __FormatTime( fields as __TimeFields mutable, readonly letters as String, readonly pattern as String ) as String
	if not __IsPlainPattern( pattern, letters ) then
		var problem = std.__PatternProblem( pattern, letters, false )
		if problem <> "" then
			precondition_violation( problem )
		endif
	endif
	return __ShowTime( fields, pattern )
endfunction

' For a part that was not read, which none of them can be
const __not_read = -1000000

' What was read from text, then what that means
class __ParsedTime
	' As read.  century and short_year are of year or iso_year
	var year = __not_read
	var century = __not_read
	var short_year = __not_read
	var month = __not_read
	var day = __not_read
	var day_of_year = __not_read
	var weekday = __not_read
	var iso_year = __not_read
	var short_iso_year = __not_read
	var iso_week = __not_read
	var sunday_week = __not_read
	var monday_week = __not_read
	var hour = __not_read
	var half_day_hour = __not_read
	var afternoon = __not_read
	var minute = __not_read
	var second = __not_read
	' 10 ** -18 seconds
	var fraction = 0
	' Minutes that the time is ahead of UTC
	var offset = __not_read
	var zone = ""

	' The date since 1970, once resolve( ) has given true
	var days = __not_read

	function has_time( ) as Boolean
		return hour <> __not_read or minute <> __not_read or second <> __not_read
	endfunction

	' The time of day, in seconds
	function seconds( ) as Int64
		var result = 0
		if hour <> __not_read then
			result = hour * 3600
		endif
		if minute <> __not_read then
			result = result + minute * 60
		endif
		if second <> __not_read then
			result = result + second
		endif
		return result
	endfunction

	' Notes a date worked out in one way, which the others have to agree with
	function agree( since as Int64 ) as Boolean
		if days = __not_read then
			days = since
		endif
		return days = since
	endfunction

	' Works out the year, date and hour from what was read.  false when there is
	' no such date or time, or two parts do not agree
	function resolve( ) as Boolean
		if not __ResolveYear( century, short_year, year ) or not __ResolveYear( century, short_iso_year, iso_year ) then
			return false
		endif
		if half_day_hour <> __not_read then
			if hour <> __not_read then
				if hour % 12 <> half_day_hour % 12 then
					return false
				endif
			elseif afternoon <> __not_read then
				hour = half_day_hour % 12 + afternoon * 12
			else
				return false
			endif
		endif
		if hour <> __not_read and afternoon <> __not_read and ( hour >= 12 ) <> ( afternoon = 1 ) then
			return false
		endif
		' Most dates are a year, month and day, which are the date when there is
		' such a day
		if year >= -32767 and year <= 32767 and month >= 1 and month <= 12 and day >= 1 and day_of_year = __not_read and sunday_week = __not_read and monday_week = __not_read and iso_week = __not_read and days = __not_read then
			if day > __DaysInMonth( year, month ) then
				return false
			endif
			days = __DaysFromCivil( year, month, day )
			if weekday <> __not_read and weekday <> __WeekdayOf( days ) then
				return false
			endif
			weekday = __WeekdayOf( days )
			return true
		endif
		if year <> __not_read then
			var first = __DaysFromCivil( year, 1, 1 )
			if month <> __not_read and day <> __not_read then
				var since = __DaysFromCivil( year, month, day )
				if __CivilFromDays( since ).month <> month or not agree( since ) then
					return false
				endif
			endif
			if day_of_year <> __not_read then
				var since = first + day_of_year - 1
				if day_of_year < 1 or __CivilFromDays( since ).year <> year or not agree( since ) then
					return false
				endif
			endif
			if weekday <> __not_read then
				' Week 1 starts on the first Sunday or Monday, and week 0 is before it
				if sunday_week <> __not_read then
					var since = first + ( 7 - __WeekdayOf( first ) ) % 7 + ( sunday_week - 1 ) * 7 + weekday
					if __CivilFromDays( since ).year <> year or not agree( since ) then
						return false
					endif
				endif
				if monday_week <> __not_read then
					var since = first + ( 8 - __WeekdayOf( first ) ) % 7 + ( monday_week - 1 ) * 7 + ( weekday + 6 ) % 7
					if __CivilFromDays( since ).year <> year or not agree( since ) then
						return false
					endif
				endif
			endif
		endif
		if iso_year <> __not_read and iso_week <> __not_read and weekday <> __not_read then
			var since = __IsoYearStart( iso_year ) + ( iso_week - 1 ) * 7 + ( weekday + 6 ) % 7
			if iso_week < 1 or __IsoYear( since ) <> iso_year or not agree( since ) then
				return false
			endif
		endif
		if days <> __not_read then
			var date = __CivilFromDays( days )
			if date.year < -32767 or date.year > 32767 then
				return false
			endif
			if ( year <> __not_read and year <> date.year ) or ( month <> __not_read and month <> date.month ) or ( day <> __not_read and day <> date.day ) or ( weekday <> __not_read and weekday <> __WeekdayOf( days ) ) then
				return false
			endif
			year = date.year
			month = date.month
			day = date.day
			weekday = __WeekdayOf( days )
		endif
		return true
	endfunction
endclass

' Works out a year from its first and last two digits, when they were read.
' Without the first, 69 to 99 are of the 1900s and the rest of the 2000s
function __ResolveYear( century as Int64, short as Int64, year as Int64 mutable ) as Boolean
	if short <> __not_read then
		var full = short
		if century = __not_read then
			if year <> __not_read then
				return std.math.abs( year ) % 100 = short
			endif
			full = short + 2000
			if short >= 69 then
				full = short + 1900
			endif
		elseif century >= 0 or short = 0 then
			full = century * 100 + short
		else
			full = century * 100 + 100 - short
		endif
		if year <> __not_read then
			return year = full
		endif
		year = full
	elseif century <> __not_read and year <> __not_read then
		return __FloorDivide( year, 100 ) = century
	endif
	return year = __not_read or ( year >= -32767 and year <= 32767 )
endfunction

' A unit of a Char8[] or Byte[] as a number, or -1 past the end
function __UnitOf( readonly units, at as Int64 ) as Int64
	if at >= units.size( ) then
		return -1
	endif
	return units[at] as UInt8 as Int64
endfunction

function __IsDigit( unit as Int64 ) as Boolean
	return unit >= 48 and unit <= 57
endfunction

function __IsSpace( unit as Int64 ) as Boolean
	return unit = 32 or ( unit >= 9 and unit <= 13 )
endfunction

' Reads a number of 1 to width digits, counting a sign when there can be one
function __ReadDigits( readonly units, at as Int64 mutable, width as Int64, signed as Boolean, value as Int64 mutable ) as Boolean
	var left = width
	var negative = false
	if signed and left > 0 and ( __UnitOf( units, at ) = 45 or __UnitOf( units, at ) = 43 ) then
		negative = __UnitOf( units, at ) = 45
		at = at + 1
		left = left - 1
	endif
	if left <= 0 or not __IsDigit( __UnitOf( units, at ) ) then
		return false
	endif
	var result = 0
	while left > 0 and __IsDigit( __UnitOf( units, at ) )
		' More than any part of a time can be, however many digits follow
		if result < 100000000 then
			result = result * 10 + __UnitOf( units, at ) - 48
		endif
		at = at + 1
		left = left - 1
	wend
	if negative then
		result = -result
	endif
	value = result
	return true
endfunction

' Reads a number for a part, which is low to high, and agrees with any before it
function __ReadPart( readonly units, at as Int64 mutable, width as Int64, signed as Boolean, low as Int64, high as Int64, part as Int64 mutable ) as Boolean
	var value = 0
	if not __ReadDigits( units, at, width, signed, value ) or value < low or value > high then
		return false
	endif
	return __SetPart( part, value )
endfunction

function __SetPart( part as Int64 mutable, value as Int64 ) as Boolean
	if part = __not_read then
		part = value
	endif
	return part = value
endfunction

' Whether name, or as much of it as count says, is next, in any case
function __NextIs( readonly units, at as Int64, readonly name as String, count as Int64 ) as Boolean
	var letters = std.as_bytes( name )
	for n = 0 to count
		var unit = __UnitOf( units, at + n )
		if unit >= 65 and unit <= 90 then
			unit = unit + 32
		endif
		var letter = letters[n] as UInt8 as Int64
		if letter >= 65 and letter <= 90 then
			letter = letter + 32
		endif
		if unit <> letter then
			return false
		endif
	next
	return true
endfunction

' The next three units as one number, in lower case when they are letters, to
' find a name by.  -1 when there are not three
function __NameKey( readonly units, at as Int64 ) as Int64
	if at + 3 > units.size( ) then
		return -1
	endif
	return ( ( units[at] as UInt8 as Int64 ) | 32 ) * 65536 + ( ( units[at + 1] as UInt8 as Int64 ) | 32 ) * 256 + ( ( units[at + 2] as UInt8 as Int64 ) | 32 )
endfunction

' The weekday, from 0 for Sunday, whose name starts with the letters of key.
' -1 when none does
function __WeekdayOfKey( key as Int64 ) as Int64
	switch key
	case &H73756E  ' sun
		return 0
	case &H6D6F6E  ' mon
		return 1
	case &H747565  ' tue
		return 2
	case &H776564  ' wed
		return 3
	case &H746875  ' thu
		return 4
	case &H667269  ' fri
		return 5
	case &H736174  ' sat
		return 6
	default
		return -1
	endswitch
endfunction

' The same of a month, from 1
function __MonthOfKey( key as Int64 ) as Int64
	switch key
	case &H6A616E  ' jan
		return 1
	case &H666562  ' feb
		return 2
	case &H6D6172  ' mar
		return 3
	case &H617072  ' apr
		return 4
	case &H6D6179  ' may
		return 5
	case &H6A756E  ' jun
		return 6
	case &H6A756C  ' jul
		return 7
	case &H617567  ' aug
		return 8
	case &H736570  ' sep
		return 9
	case &H6F6374  ' oct
		return 10
	case &H6E6F76  ' nov
		return 11
	case &H646563  ' dec
		return 12
	default
		return -1
	endswitch
endfunction

' Reads a name, or its first three letters
function __ReadName( readonly units, at as Int64 mutable, readonly name as String ) as Boolean
	if not __NextIs( units, at, name, 3 ) then
		return false
	endif
	var letters = std.as_bytes( name )
	var size = letters.size( )
	var full = true
	for n = 3 to size
		var unit = __UnitOf( units, at + n )
		if unit >= 65 and unit <= 90 then
			unit = unit + 32
		endif
		var letter = letters[n] as UInt8 as Int64
		if letter >= 65 and letter <= 90 then
			letter = letter + 32
		endif
		if unit <> letter then
			full = false
			break
		endif
	next
	if full then
		at = at + size
	else
		at = at + 3
	endif
	return true
endfunction

' Reads the digits of a fraction of a second, at most count and at least 1.
' Those past 18 are not used
function __ReadFraction( readonly units, at as Int64 mutable, count as Int64, fraction as Int64 mutable ) as Boolean
	if not __IsDigit( __UnitOf( units, at ) ) then
		return false
	endif
	var unit = 100000000000000000
	var left = count
	fraction = 0
	while left > 0 and __IsDigit( __UnitOf( units, at ) )
		fraction = fraction + ( __UnitOf( units, at ) - 48 ) * unit
		unit = unit / 10
		at = at + 1
		left = left - 1
	wend
	return true
endfunction

' Reads what pattern, which is known to be one, says.  decimals is how many the
' seconds can have
function __ReadTime( readonly units, at as Int64 mutable, readonly pattern as String, decimals as Int64, parsed as __ParsedTime mutable ) as Boolean
	var letters = std.as_bytes( pattern )
	var n = 0
	while n < letters.size( )
		var letter = letters[n] as UInt8 as Int64
		n = n + 1
		if __IsSpace( letter ) then
			while __IsSpace( __UnitOf( units, at ) )
				at = at + 1
			wend
			continue
		endif
		if letter <> 37 then
			if __UnitOf( units, at ) <> letter then
				return false
			endif
			at = at + 1
			continue
		endif
		var width = -1
		while n < letters.size( ) and ( letters[n] as UInt8 ) >= 48u8 and ( letters[n] as UInt8 ) <= 57u8
			if width < 0 then
				width = 0
			endif
			width = width * 10 + ( ( letters[n] as UInt8 ) - 48u8 ) as Int64
			n = n + 1
		wend
		letter = letters[n] as UInt8 as Int64
		var modified = letter = 69 or letter = 79
		if modified then
			n = n + 1
			letter = letters[n] as UInt8 as Int64
		endif
		n = n + 1
		if not __ReadLetter( units, at, letter, width, modified, decimals, parsed ) then
			return false
		endif
	wend
	return true
endfunction

' What a pattern says as a table of numbers, one for each space, unit that has
' to be there or % letter, in order.  A unit is itself and space is 256.  A
' letter is 512, with it in the next 8 bits, then 1 when it was modified and then
' its width and 1, or 0 for none
function __StepsOf( readonly pattern as String ) as Int64[]
	var letters = std.as_bytes( pattern )
	var steps as Int64[]
	var at = 0
	while at < letters.size( )
		var letter = letters[at] as UInt8 as Int64
		at = at + 1
		if __IsSpace( letter ) then
			steps.append( 256 )
		elseif letter <> 37 then
			steps.append( letter )
		else
			var width = -1
			while at < letters.size( ) and ( letters[at] as UInt8 ) >= 48u8 and ( letters[at] as UInt8 ) <= 57u8
				if width < 0 then
					width = 0
				endif
				width = width * 10 + ( ( letters[at] as UInt8 ) - 48u8 ) as Int64
				at = at + 1
			wend
			letter = letters[at] as UInt8 as Int64
			var modified = 0
			if letter = 69 or letter = 79 then
				modified = 1
				at = at + 1
				letter = letters[at] as UInt8 as Int64
			endif
			at = at + 1
			steps.append( 512 + letter * 1024 + modified * 262144 + ( width + 1 ) * 524288 )
		endif
	wend
	return steps
endfunction

' __ReadTime for a pattern known while compiling, of its steps.  The compiler
' unrolls it, and each step is then its own code
function __ReadSteps( readonly units, at as Int64 mutable, readonly steps, decimals as Int64, parsed as __ParsedTime mutable ) as Boolean
	foreach item in steps
		if item = 256 then
			while __IsSpace( __UnitOf( units, at ) )
				at = at + 1
			wend
		elseif item < 256 then
			if __UnitOf( units, at ) <> item then
				return false
			endif
			at = at + 1
		elseif not std.optimization.inline( __ReadLetter( units, at, item / 1024 % 256, item / 524288 - 1, item / 262144 % 2 = 1, decimals, parsed ) ) then
			return false
		endif
	next
	return true
endfunction

' width, or what it is when a pattern has none
function __WidthOr( width as Int64, usual as Int64 ) as Int64
	if width < 0 then
		return usual
	endif
	return width
endfunction

function __ReadLetter( readonly units, at as Int64 mutable, letter as Int64, width as Int64, modified as Boolean, decimals as Int64, parsed as __ParsedTime mutable ) as Boolean
	var two = __WidthOr( width, 2 )
	switch letter
	case 97, 65  ' a A
		var n = __WeekdayOfKey( __NameKey( units, at ) )
		return n >= 0 and __ReadName( units, at, __WeekdayName( n ) ) and __SetPart( parsed.weekday, n )
	case 98, 66, 104  ' b B h
		var n = __MonthOfKey( __NameKey( units, at ) )
		return n >= 0 and __ReadName( units, at, __MonthName( n ) ) and __SetPart( parsed.month, n )
	case 99  ' c
		return __ReadTime( units, at, "%a %b %e %T %Y", decimals, parsed )
	case 67  ' C
		return __ReadPart( units, at, two, true, -328, 327, parsed.century )
	case 100, 101  ' d e
		return __ReadPart( units, at, two, false, 1, 31, parsed.day )
	case 68, 120  ' D x
		return __ReadTime( units, at, "%m/%d/%y", decimals, parsed )
	case 70  ' F
		return __ReadPart( units, at, __WidthOr( width, 4 ), true, -32767, 32767, parsed.year ) and __ReadTime( units, at, "-%m-%d", decimals, parsed )
	case 103  ' g
		return __ReadPart( units, at, two, false, 0, 99, parsed.short_iso_year )
	case 71  ' G
		return __ReadPart( units, at, __WidthOr( width, 4 ), true, -32767, 32767, parsed.iso_year )
	case 72  ' H
		return __ReadPart( units, at, two, false, 0, 23, parsed.hour )
	case 73  ' I
		return __ReadPart( units, at, two, false, 1, 12, parsed.half_day_hour )
	case 106  ' j
		return __ReadPart( units, at, __WidthOr( width, 3 ), false, 0, 100000000, parsed.day_of_year )
	case 109  ' m
		return __ReadPart( units, at, two, false, 1, 12, parsed.month )
	case 77  ' M
		return __ReadPart( units, at, two, false, 0, 59, parsed.minute )
	case 110  ' n
		if not __IsSpace( __UnitOf( units, at ) ) then
			return false
		endif
		at = at + 1
		return true
	case 112  ' p
		if __NextIs( units, at, "AM", 2 ) then
			at = at + 2
			return __SetPart( parsed.afternoon, 0 )
		endif
		if __NextIs( units, at, "PM", 2 ) then
			at = at + 2
			return __SetPart( parsed.afternoon, 1 )
		endif
		return false
	case 114  ' r
		return __ReadTime( units, at, "%I:%M:%S %p", decimals, parsed )
	case 82  ' R
		return __ReadTime( units, at, "%H:%M", decimals, parsed )
	case 83  ' S
		' A width counts the point and the digits after it
		var start = at
		var whole = two
		if whole > 2 then
			whole = 2
		endif
		if not __ReadPart( units, at, whole, false, 0, 60, parsed.second ) then
			return false
		endif
		var left = __WidthOr( width, 100 ) - ( at - start ) - 1
		if left > decimals then
			left = decimals
		endif
		if left > 0 and __UnitOf( units, at ) = 46 and __IsDigit( __UnitOf( units, at + 1 ) ) then
			at = at + 1
			return __ReadFraction( units, at, left, parsed.fraction )
		endif
		return true
	case 116  ' t
		if __IsSpace( __UnitOf( units, at ) ) then
			at = at + 1
		endif
		return true
	case 84, 88  ' T X
		return __ReadTime( units, at, "%H:%M:%S", decimals, parsed )
	case 117  ' u
		var number = 0
		return __ReadDigits( units, at, __WidthOr( width, 1 ), false, number ) and number >= 1 and number <= 7 and __SetPart( parsed.weekday, number % 7 )
	case 85  ' U
		return __ReadPart( units, at, two, false, 0, 53, parsed.sunday_week )
	case 86  ' V
		return __ReadPart( units, at, two, false, 1, 53, parsed.iso_week )
	case 119  ' w
		return __ReadPart( units, at, __WidthOr( width, 1 ), false, 0, 6, parsed.weekday )
	case 87  ' W
		return __ReadPart( units, at, two, false, 0, 53, parsed.monday_week )
	case 121  ' y
		return __ReadPart( units, at, two, false, 0, 99, parsed.short_year )
	case 89  ' Y
		return __ReadPart( units, at, __WidthOr( width, 4 ), true, -32767, 32767, parsed.year )
	case 122  ' z
		return __ReadOffset( units, at, modified, parsed.offset )
	case 90  ' Z
		var name as Char8[]
		var unit = __UnitOf( units, at )
		while __IsDigit( unit ) or ( unit >= 65 and unit <= 90 ) or ( unit >= 97 and unit <= 122 ) or unit = 95 or unit = 47 or unit = 45 or unit = 43
			name.append( unit as UInt8 as Char8 )
			at = at + 1
			unit = __UnitOf( units, at )
		wend
		parsed.zone = String( name )
		return not name.is_empty( )
	endswitch
	if __UnitOf( units, at ) <> 37 then
		return false
	endif
	at = at + 1
	return true
endfunction

' Reads +hh or +hhmm, or with a colon +h, +hh, +h:mm or +hh:mm
function __ReadOffset( readonly units, at as Int64 mutable, colon as Boolean, offset as Int64 mutable ) as Boolean
	var sign = __UnitOf( units, at )
	if sign <> 43 and sign <> 45 then
		return false
	endif
	at = at + 1
	var start = at
	var hours = 0
	if not __ReadDigits( units, at, 2, false, hours ) or ( not colon and at <> start + 2 ) then
		return false
	endif
	var minutes = 0
	if colon and __UnitOf( units, at ) = 58 then
		at = at + 1
		if not __ReadTwo( units, at, minutes ) then
			return false
		endif
	elseif not colon and __IsDigit( __UnitOf( units, at ) ) then
		if not __ReadTwo( units, at, minutes ) then
			return false
		endif
	endif
	if hours > 24 or minutes > 59 then
		return false
	endif
	var total = hours * 60 + minutes
	if sign = 45 then
		total = -total
	endif
	return __SetPart( offset, total )
endfunction

' Reads a number of exactly two digits
function __ReadTwo( readonly units, at as Int64 mutable, value as Int64 mutable ) as Boolean
	if at + 2 > units.size( ) then
		return false
	endif
	var tens = units[at] as UInt8 as Int64 - 48
	var ones = units[at + 1] as UInt8 as Int64 - 48
	if tens < 0 or tens > 9 or ones < 0 or ones > 9 then
		return false
	endif
	value = tens * 10 + ones
	at = at + 2
	return true
endfunction

' Reads unit when it is next
function __Skip( readonly units, at as Int64 mutable, unit as Int64 ) as Boolean
	if __UnitOf( units, at ) <> unit then
		return false
	endif
	at = at + 1
	return true
endfunction

' Reads all of units as an ISO 8601 date, or date and time, either both with
' separators or both without
function __ReadIso( readonly units, parsed as __ParsedTime mutable ) as Boolean
	var date_end = 0
	while date_end < units.size( ) and __UnitOf( units, date_end ) <> 84
		date_end = date_end + 1
	wend
	var separated = date_end >= 10 and __UnitOf( units, date_end - 3 ) = 45 and __UnitOf( units, date_end - 6 ) = 45
	var year_end = date_end - 4
	if separated then
		year_end = date_end - 6
	endif
	' A year is 4 digits, or a sign and at least 4
	var at = 0
	var sign = __UnitOf( units, 0 )
	var signed = sign = 43 or sign = 45
	if ( signed and year_end < 5 ) or ( not signed and year_end <> 4 ) then
		return false
	endif
	if signed then
		if not __ReadDigits( units, at, year_end, signed, parsed.year ) or at <> year_end or parsed.year < -32767 or parsed.year > 32767 then
			return false
		endif
	else
		var century = 0
		var short_year = 0
		if not __ReadTwo( units, at, century ) or not __ReadTwo( units, at, short_year ) then
			return false
		endif
		parsed.year = century * 100 + short_year
	endif
	if separated and not __Skip( units, at, 45 ) then
		return false
	endif
	if not __ReadTwo( units, at, parsed.month ) or parsed.month < 1 or parsed.month > 12 then
		return false
	endif
	if separated and not __Skip( units, at, 45 ) then
		return false
	endif
	if not __ReadTwo( units, at, parsed.day ) or parsed.day < 1 or parsed.day > __DaysInMonth( parsed.year, parsed.month ) or at <> date_end then
		return false
	endif
	' All that resolve( ) would work out
	parsed.days = __DaysFromCivil( parsed.year, parsed.month, parsed.day )
	parsed.weekday = __WeekdayOf( parsed.days )
	if at = units.size( ) then
		return true
	endif
	at = at + 1
	if not __ReadTwo( units, at, parsed.hour ) or parsed.hour > 24 then
		return false
	endif
	if separated and not __Skip( units, at, 58 ) then
		return false
	endif
	if not __ReadTwo( units, at, parsed.minute ) or parsed.minute > 59 then
		return false
	endif
	var more = __IsDigit( __UnitOf( units, at ) )
	if separated then
		more = __Skip( units, at, 58 )
	endif
	if more then
		' 60 is a leap second, which is the start of the next minute
		if not __ReadTwo( units, at, parsed.second ) or parsed.second > 60 then
			return false
		endif
		if __Skip( units, at, 46 ) or __Skip( units, at, 44 ) then
			if not __ReadFraction( units, at, units.size( ), parsed.fraction ) then
				return false
			endif
		endif
	endif
	' 24:00 is the end of the day
	if parsed.hour = 24 and ( parsed.seconds( ) <> 86400 or parsed.fraction <> 0 ) then
		return false
	endif
	if at = units.size( ) then
		return true
	endif
	if __Skip( units, at, 90 ) then
		parsed.offset = 0
		return at = units.size( )
	endif
	' The hours have both digits, and minutes a colon when the rest has them
	var start = at
	if not __ReadOffset( units, at, separated, parsed.offset ) then
		return false
	endif
	return at = units.size( ) and ( at = start + 3 or at = start + 5 or at = start + 6 ) and ( not separated or at <> start + 5 )
endfunction

' Whether an integer type can hold n
function __Holds( T as Type const, n as Int128 ) as Boolean
	if T is Int128 then
		return true
	endif
	var bits = std.refl.bits( T )
	var limit = 1 as Int128
	for k = 1 to bits
		limit = limit * ( 2 as Int128 )
	next
	if T is Int8 or T is Int16 or T is Int32 or T is Int64 then
		return n >= -limit and n < limit
	endif
	return n >= ( 0 as Int128 ) and n - limit < limit
endfunction

' How many decimals the seconds of a time that counts Period with a Rep can have
function __DecimalsOf( Rep as Type const, Period as Type const ) as Int64
	if __is_float( Rep ) then
		return 9
	endif
	const parts = __SecondParts( Period.Num, Period.Den )
	return __ZerosOf( parts )
endfunction

' The letters of a pattern that a clock's times have something for
' One less, in its own unit
function __JustBefore( of R, P )( time as std.time.BasicDuration( of R, P ) ) as std.time.BasicDuration( of R, P )
	return std.time.BasicDuration( of R, P )( time.count( ) - ( 1 as R ) )
endfunction

function __HasDate( Clock as Type const ) as Boolean
	return Clock is std.time.SystemClock or Clock is std.time.LocalClock or __CountsLeaps( Clock )
endfunction

function __CountsLeaps( Clock as Type const ) as Boolean
	return Clock is std.time.UtcClock or Clock is std.time.TaiClock or Clock is std.time.GpsClock
endfunction

function __ClockLetters( Clock as Type const ) as String
	if __HasDate( Clock ) and not Clock is std.time.LocalClock then
		return "aAbBcCdDeFgGhHIjmMprRSTuUVwWxXyYzZ"
	endif
	if Clock is std.time.LocalClock then
		return "aAbBcCdDeFgGhHIjmMprRSTuUVwWxXyY"
	endif
	return ""
endfunction

' Checks a pattern to read with, while compiling when it is known then
function __CheckPattern( readonly pattern as String ) as Boolean
	var problem = std.__PatternProblem( pattern, "*", true )
	if problem <> "" then
		std.compile_error( "The pattern \"" + pattern + "\" of std.time.parse: " + problem )
	endif
	return true
endfunction

namespace std.time
	' A length of time, which can be negative: a count, a Rep, of units that are
	' each Period seconds, a std.Ratio.  Converting with AS is only possible when
	' nothing is lost, and cast, floor, ceil and round do the rest
	class BasicDuration( of Rep, Period ) where Period.Num > 0
		private var units as Rep

		function BasicDuration( )
		endfunction

		function BasicDuration( readonly count as Rep )
			units = count
		endfunction

		function BasicDuration( of R, P )( readonly other as std.time.BasicDuration( of R, P ) ) where __LosesNothing( R, P, Rep, Period )
			units = __CastTime( other, std.time.BasicDuration( of Rep, Period ) ).count( )
		endfunction

		function count( ) as Rep
			return units
		endfunction

		' In another kind of duration, without the part of a unit that does not
		' fit, as for a conversion of a floating point number to an integer
		function cast( T as Type const ) as T
			return __CastTime( self, T )
		endfunction

		' The closest that is not more, not less, and either, with halves to the
		' even one
		function floor( T as Type const ) as T
			var result = __CastTime( self, T )
			if __LikeTime( result, Rep ) > __LikeTime( self, T.Rep ) then
				return result - T( 1 as T.Rep )
			endif
			return result
		endfunction

		function ceil( T as Type const ) as T
			var result = __CastTime( self, T )
			if __LikeTime( result, Rep ) < __LikeTime( self, T.Rep ) then
				return result + T( 1 as T.Rep )
			endif
			return result
		endfunction

		function round( T as Type const ) as T where __is_integer( T.Rep )
			var below = floor( T )
			var above = below + T( 1 as T.Rep )
			var to_below = __LikeTime( self, T.Rep ) - __LikeTime( below, Rep )
			var to_above = __LikeTime( above, Rep ) - __LikeTime( self, T.Rep )
			if to_below < to_above then
				return below
			elseif to_above < to_below or below.count( ) % ( 2 as T.Rep ) <> ( 0 as T.Rep ) then
				return above
			endif
			return below
		endfunction

		function abs( ) as std.time.BasicDuration( of Rep, Period )
			if units < ( 0 as Rep ) then
				return std.time.BasicDuration( of Rep, Period )( -units )
			endif
			return self
		endfunction

		function nanoseconds( ) as Int64
			return __CastTime( self, std.time.BasicDuration( of Int64, std.Nano ) ).count( )
		endfunction

		function seconds( ) as Float64
			return __CastTime( self, std.time.BasicDuration( of Float64, std.One ) ).count( )
		endfunction

		' The count and the unit, such as 90min.  A Duration is in the largest unit
		' that it has one of instead, with up to 3 decimals, which are not rounded,
		' such as 12.4ms
		operator as String
			if Rep is Int64 and Period is std.Nano then
				return __TimeText( units as Int64 )
			endif
			return units as String + __TimeUnit( Period.Num, Period.Den )
		endoperator

		' As a pattern of % and letters says, such as %H:%M:%S
		function format( readonly pattern as String ) as String
			var fields = __TimeFields( )
			std.time.HhMmSs( of std.time.BasicDuration( of Rep, Period ) )( self ).__Fill( fields )
			fields.count = abs( ).count( ) as String
			fields.unit = __TimeUnit( Period.Num, Period.Den )
			fields.whole_days = abs( ).floor( std.time.Days ).count( )
			return __FormatTime( fields, __letters, pattern )
		endfunction

		const __letters = "HIjMpqQrRSTX"

		function __Decimals( ) as Int64
			return __DecimalsOf( Rep, Period )
		endfunction

		' Becomes the time that was read.  false when there is none
		function __Take( readonly parsed as __ParsedTime ) as Boolean
			var since = parsed.seconds( )
			if parsed.day_of_year <> __not_read then
				since = since + parsed.day_of_year * 86400
			elseif not parsed.has_time( ) then
				return false
			endif
			return __SetSeconds( since, parsed.fraction )
		endfunction

		' Becomes that many seconds and 10 ** -18 seconds, without the part of a
		' unit that does not fit.  false when Rep cannot hold it
		function __SetSeconds( since as Int64, fraction as Int64 ) as Boolean
			if __is_float( Rep ) then
				units = ( ( since as Float64 + fraction as Float64 / 1000000000000000000.0 ) * ( Period.Den as Float64 ) / ( Period.Num as Float64 ) ) as Rep
				return true
			else
				if Rep is Int64 and Period.Num = 1 and 1000000000000000000 % Period.Den = 0 then
					' The usual units need no more than an Int64, other than for the last
					' second that fits
					var limit = Int64.Max / Period.Den - 1
					if since >= -limit and since <= limit then
						units = ( since * Period.Den + fraction / ( 1000000000000000000 / Period.Den ) ) as Rep
						return true
					endif
				endif
				var den = Period.Den as Int128
				var num = Period.Num as Int128
				var parts = since as Int128 * den + fraction as Int128 * den / ( 1000000000000000000 as Int128 )
				var count = parts / num
				if parts % num < ( 0 as Int128 ) then
					count = count - ( 1 as Int128 )
				endif
				if not __Holds( Rep, count ) then
					return false
				endif
				units = count as Rep
				return true
			endif
		endfunction
	endclass

	' The one to use when nothing asks for another: whole nanoseconds, up to about
	' 292 years
	alias Duration = std.time.BasicDuration( of Int64, std.Nano )
	alias Nanoseconds = std.time.BasicDuration( of Int64, std.Nano )
	alias Microseconds = std.time.BasicDuration( of Int64, std.Micro )
	alias Milliseconds = std.time.BasicDuration( of Int64, std.Milli )
	alias Seconds = std.time.BasicDuration( of Int64, std.One )
	alias Minutes = std.time.BasicDuration( of Int64, std.Ratio( of 60, 1 ) )
	alias Hours = std.time.BasicDuration( of Int64, std.Ratio( of 3600, 1 ) )
	alias Days = std.time.BasicDuration( of Int64, std.Ratio( of 86400, 1 ) )
	alias Weeks = std.time.BasicDuration( of Int64, std.Ratio( of 604800, 1 ) )
	' The average length of a month and a year of the Gregorian calendar.  Adding
	' them to a std.calendar.YearMonthDay counts months and years instead
	alias Months = std.time.BasicDuration( of Int64, std.Ratio( of 2629746, 1 ) )
	alias Years = std.time.BasicDuration( of Int64, std.Ratio( of 31556952, 1 ) )

	' A time of a Clock: how long, a D, since the clock's epoch.  Times of
	' different clocks do not mix
	class BasicTimePoint( of Clock, D )
		alias Duration = D

		private var since as D

		function BasicTimePoint( )
		endfunction

		function BasicTimePoint( readonly time_since_epoch as D )
			since = time_since_epoch
		endfunction

		function BasicTimePoint( of E )( other as std.time.BasicTimePoint( of Clock, E ) ) where __LosesNothing( E.Rep, E.Period, D.Rep, D.Period )
			since = other.time_since_epoch( ).cast( D )
		endfunction

		function time_since_epoch( ) as D
			return since
		endfunction

		' The time in units of another duration, as for the durations' own
		function cast( T as Type const ) as std.time.BasicTimePoint( of Clock, T )
			return std.time.BasicTimePoint( of Clock, T )( since.cast( T ) )
		endfunction

		function floor( T as Type const ) as std.time.BasicTimePoint( of Clock, T )
			return std.time.BasicTimePoint( of Clock, T )( since.floor( T ) )
		endfunction

		function ceil( T as Type const ) as std.time.BasicTimePoint( of Clock, T )
			return std.time.BasicTimePoint( of Clock, T )( since.ceil( T ) )
		endfunction

		function round( T as Type const ) as std.time.BasicTimePoint( of Clock, T )
			return std.time.BasicTimePoint( of Clock, T )( since.round( T ) )
		endfunction

		' A SystemClock's or LocalClock's as a date, and the time of day unless it
		' counts days.  A UtcClock's, TaiClock's or GpsClock's with both, and
		' another clock's as the time since its epoch
		operator as String
			if Clock is std.time.SystemClock or Clock is std.time.LocalClock then
				var days = since.floor( std.time.Days )
				var date = __CivilFromDays( days.count( ) )
				var text = __YearText( date.year ) + "-" + __Digits( date.month, 2 ) + "-" + __Digits( date.day, 2 )
				if D.Period.Den = 1 and D.Period.Num % 86400 = 0 then
					return text
				endif
				return text + " " + std.time.__TimeOfDay( since, days ) as String
			elseif __CountsLeaps( Clock ) then
				return format( "%F %T" )
			endif
			return since as String
		endoperator

		' As a pattern of % and letters says, such as %Y-%m-%d %H:%M
		function format( readonly pattern as String ) as String where __HasDate( Clock )
			var fields = __TimeFields( )
			__Fill( fields )
			return __FormatTime( fields, __ClockLetters( Clock ), pattern )
		endfunction

		function __Fill( fields as __TimeFields mutable )
			if Clock is std.time.UtcClock then
				var info = std.time.__leap_info( since.floor( std.time.Seconds ).count( ) )
				__FillFrom( since - info.elapsed, fields )
				if info.is_leap_second then
					fields.seconds = 60
				endif
			elseif Clock is std.time.TaiClock then
				__FillFrom( since - std.time.Seconds( std.time.__tai_epoch ), fields )
				fields.zone = "TAI"
			elseif Clock is std.time.GpsClock then
				__FillFrom( since + std.time.Seconds( std.time.__gps_epoch ), fields )
				fields.zone = "GPS"
			else
				__FillFrom( since, fields )
			endif
		endfunction

		private function __FillFrom( of E )( time as E, fields as __TimeFields mutable )
			var days = time.floor( std.time.Days )
			fields.set_days( days.count( ) )
			std.time.__TimeOfDay( time, days ).__Fill( fields )
		endfunction

		' A local time has none for z and Z, which is only known when the program runs
		const __letters = "aAbBcCdDeFgGhHIjmMprRSTuUVwWxXyYzZ"

		function __Decimals( ) as Int64
			return __DecimalsOf( D.Rep, D.Period )
		endfunction

		function __TakesLeaps( ) where Clock is std.time.UtcClock
		endfunction

		' Becomes the time that was read, in UTC unless it is a LocalClock's.  false when
		' there is no date
		function __Take( readonly parsed as __ParsedTime ) as Boolean
			if __ClockLetters( Clock ) = "" or parsed.days = __not_read then
				return false
			endif
			var seconds = parsed.days * 86400 + parsed.seconds( )
			if not Clock is std.time.LocalClock and parsed.offset <> __not_read then
				seconds = seconds - parsed.offset * 60
			endif
			if Clock is std.time.UtcClock then
				' 60 has to be a leap second
				var extra = 0
				if parsed.second = 60 then
					extra = 1
				endif
				seconds = seconds - extra
				seconds = seconds + std.time.__leaps_at( seconds ) + extra
				if std.time.__leap_info( seconds ).is_leap_second <> ( extra = 1 ) then
					return false
				endif
			elseif Clock is std.time.TaiClock then
				seconds = seconds + std.time.__tai_epoch
			elseif Clock is std.time.GpsClock then
				seconds = seconds - std.time.__gps_epoch
			endif
			return since.__SetSeconds( seconds, parsed.fraction )
		endfunction
	endclass

	' The time that has passed, which never goes back.  Its epoch means nothing,
	' so its times are only for comparing with others of the same run
	class SteadyClock
		alias Duration = std.time.Duration
		alias TimePoint = std.time.BasicTimePoint( of std.time.SteadyClock, Duration )

		unsafe function now( ) as TimePoint
			return TimePoint( Duration( __TimeNow( ) ) )
		endfunction
	endclass

	' The date and time in UTC, since 1970-01-01 and without leap seconds.  It
	' can be set, so it can go back
	class SystemClock
		alias Duration = std.time.Duration
		alias TimePoint = std.time.BasicTimePoint( of std.time.SystemClock, Duration )

		' When its times are 0, as a time of the SystemClock.  The other clocks that
		' tell the date have one too
		const epoch = std.time.BasicTimePoint( of std.time.SystemClock, std.time.Seconds )( )

		unsafe function now( ) as TimePoint
			return TimePoint( Duration( __SystemTimeNow( ) ) )
		endfunction
	endclass

	' For dates and times without a time zone.  It has no now( )
	class LocalClock
	endclass

	' The first second of 1958 before that of 1970, and the start of 6 January 1980
	' after it
	const __tai_epoch = 378691200
	const __gps_epoch = 315964800

	' The date and time in UTC, since 1970-01-01, counting leap seconds, so that
	' subtracting gives the time that passed
	class UtcClock
		alias Duration = std.time.Duration
		alias TimePoint = std.time.BasicTimePoint( of std.time.UtcClock, Duration )

		const epoch = std.time.BasicTimePoint( of std.time.SystemClock, std.time.Seconds )( )

		function now( ) as TimePoint
			return from_sys( std.time.SystemClock( ).now( ) )
		endfunction

		' A leap second is the last time before it that D can tell
		function to_sys( of D )( time as std.time.BasicTimePoint( of std.time.UtcClock, D ) ) as std.time.BasicTimePoint( of std.time.SystemClock, std.refl.typeof( std.refl.value( D ) + std.refl.value( std.time.Seconds ) ) )
			alias Result = std.refl.typeof( std.refl.value( D ) + std.refl.value( std.time.Seconds ) )
			var info = std.time.leap_second_info( time )
			var since = time.time_since_epoch( ) - info.elapsed
			if info.is_leap_second then
				since = __JustBefore( ( since.floor( std.time.Seconds ) + std.time.Seconds( 1 ) ).cast( Result ) )
			endif
			return std.time.BasicTimePoint( of std.time.SystemClock, Result )( since )
		endfunction

		function from_sys( of D )( time as std.time.BasicTimePoint( of std.time.SystemClock, D ) ) as std.time.BasicTimePoint( of std.time.UtcClock, std.refl.typeof( std.refl.value( D ) + std.refl.value( std.time.Seconds ) ) )
			alias Result = std.refl.typeof( std.refl.value( D ) + std.refl.value( std.time.Seconds ) )
			var since = time.time_since_epoch( )
			return std.time.BasicTimePoint( of std.time.UtcClock, Result )( since + std.time.Seconds( std.time.__leaps_at( since.floor( std.time.Seconds ).count( ) ) ) )
		endfunction
	endclass

	' International Atomic Time, since 1958-01-01.  It has no leap seconds, and is
	' 37 seconds ahead of UTC since 2017
	class TaiClock
		alias Duration = std.time.Duration
		alias TimePoint = std.time.BasicTimePoint( of std.time.TaiClock, Duration )

		' TAI's 1958 began 10 seconds before that of UTC as it is counted here
		const epoch = std.time.BasicTimePoint( of std.time.SystemClock, std.time.Seconds )( std.time.Seconds( -378691210 ) )

		function now( ) as TimePoint
			return from_utc( std.time.UtcClock( ).now( ) )
		endfunction

		function to_utc( of D )( time as std.time.BasicTimePoint( of std.time.TaiClock, D ) ) as std.time.BasicTimePoint( of std.time.UtcClock, std.refl.typeof( std.refl.value( D ) + std.refl.value( std.time.Seconds ) ) )
			alias Result = std.refl.typeof( std.refl.value( D ) + std.refl.value( std.time.Seconds ) )
			return std.time.BasicTimePoint( of std.time.UtcClock, Result )( time.time_since_epoch( ) - std.time.Seconds( std.time.__tai_epoch + 10 ) )
		endfunction

		function from_utc( of D )( time as std.time.BasicTimePoint( of std.time.UtcClock, D ) ) as std.time.BasicTimePoint( of std.time.TaiClock, std.refl.typeof( std.refl.value( D ) + std.refl.value( std.time.Seconds ) ) )
			alias Result = std.refl.typeof( std.refl.value( D ) + std.refl.value( std.time.Seconds ) )
			return std.time.BasicTimePoint( of std.time.TaiClock, Result )( time.time_since_epoch( ) + std.time.Seconds( std.time.__tai_epoch + 10 ) )
		endfunction
	endclass

	' The time of the Global Positioning System, since 1980-01-06.  It has no leap
	' seconds, and is always 19 seconds behind TAI
	class GpsClock
		alias Duration = std.time.Duration
		alias TimePoint = std.time.BasicTimePoint( of std.time.GpsClock, Duration )

		const epoch = std.time.BasicTimePoint( of std.time.SystemClock, std.time.Seconds )( std.time.Seconds( 315964800 ) )

		function now( ) as TimePoint
			return from_utc( std.time.UtcClock( ).now( ) )
		endfunction

		' UTC had 9 leap seconds when it began
		function to_utc( of D )( time as std.time.BasicTimePoint( of std.time.GpsClock, D ) ) as std.time.BasicTimePoint( of std.time.UtcClock, std.refl.typeof( std.refl.value( D ) + std.refl.value( std.time.Seconds ) ) )
			alias Result = std.refl.typeof( std.refl.value( D ) + std.refl.value( std.time.Seconds ) )
			return std.time.BasicTimePoint( of std.time.UtcClock, Result )( time.time_since_epoch( ) + std.time.Seconds( std.time.__gps_epoch + 9 ) )
		endfunction

		function from_utc( of D )( time as std.time.BasicTimePoint( of std.time.UtcClock, D ) ) as std.time.BasicTimePoint( of std.time.GpsClock, std.refl.typeof( std.refl.value( D ) + std.refl.value( std.time.Seconds ) ) )
			alias Result = std.refl.typeof( std.refl.value( D ) + std.refl.value( std.time.Seconds ) )
			return std.time.BasicTimePoint( of std.time.GpsClock, Result )( time.time_since_epoch( ) - std.time.Seconds( std.time.__gps_epoch + 9 ) )
		endfunction
	endclass

	' A second that UTC has more, or less when value is -1, than others: the one
	' just before date
	class LeapSecond
		var date as std.time.BasicTimePoint( of std.time.SystemClock, std.time.Seconds )
		var value as std.time.Seconds
	endclass

	' All that have been announced, in order
	unsafe function leap_seconds( ) as std.time.LeapSecond[]
		var result as std.time.LeapSecond[]
		var date = 0
		var value = __LeapSecondAt( 0, date )
		while value <> 0
			var leap = std.time.LeapSecond( )
			leap.date = std.time.SysSeconds( std.time.Seconds( date ) )
			leap.value = std.time.Seconds( value )
			result.append( leap )
			value = __LeapSecondAt( result.size( ), date )
		wend
		return result
	endfunction

	' How many leap seconds there have been since 1970 at a time, and whether it is
	' in one, which is then one of them
	class LeapSecondInfo
		var is_leap_second = false
		var elapsed as std.time.Seconds
	endclass

	function leap_second_info( of D )( time as std.time.BasicTimePoint( of std.time.UtcClock, D ) ) as std.time.LeapSecondInfo
		return std.time.__leap_info( time.time_since_epoch( ).floor( std.time.Seconds ).count( ) )
	endfunction

	unsafe function __leap_info( time as Int64 ) as std.time.LeapSecondInfo
		var result = std.time.LeapSecondInfo( )
		var is_leap = 0
		result.elapsed = std.time.Seconds( __LeapSecondsOfUtc( time, is_leap ) )
		result.is_leap_second = is_leap <> 0
		return result
	endfunction

	unsafe function __leaps_at( time as Int64 ) as Int64
		return __LeapSecondsAt( time )
	endfunction

	' Whether it says how to convert, and otherwise only when its epoch was
	function __has_to_sys( Clock as Type const ) as Boolean
		return std.refl.is_valid( Clock( ).to_sys( std.refl.value( std.time.BasicTimePoint( of Clock, std.time.Seconds ) ) ) )
	endfunction

	function __has_utc( Clock as Type const ) as Boolean
		return Clock is std.time.UtcClock or std.refl.is_valid( Clock( ).to_utc( std.refl.value( std.time.BasicTimePoint( of Clock, std.time.Seconds ) ) ) )
	endfunction

	function __has_only_epoch( Clock as Type const ) as Boolean
		return not Clock is std.time.SystemClock and not std.time.__has_to_sys( Clock ) and not std.time.__has_utc( Clock ) and std.refl.is_valid( std.refl.value( std.time.SysSeconds ) - Clock.epoch )
	endfunction

	function __has_sys( Clock as Type const ) as Boolean
		return Clock is std.time.SystemClock or std.time.__has_to_sys( Clock ) or std.time.__has_only_epoch( Clock )
	endfunction

	function __to_sys( of Clock, D )( readonly time as std.time.BasicTimePoint( of Clock, D ) ) as std.refl.typeof( Clock( ).to_sys( std.refl.value( std.time.BasicTimePoint( of Clock, D ) ) ) ) where std.time.__has_to_sys( Clock )
		return Clock( ).to_sys( time )
	endfunction

	function __to_sys( of Clock, D )( time as std.time.BasicTimePoint( of Clock, D ) ) as std.refl.typeof( Clock.epoch + std.refl.value( D ) ) where std.time.__has_only_epoch( Clock )
		return Clock.epoch + time.time_since_epoch( )
	endfunction

	function __from_sys( of D )( readonly time as std.time.BasicTimePoint( of std.time.SystemClock, D ), Clock as Type const ) as std.refl.typeof( Clock( ).from_sys( std.refl.value( std.time.BasicTimePoint( of std.time.SystemClock, D ) ) ) ) where std.time.__has_to_sys( Clock )
		return Clock( ).from_sys( time )
	endfunction

	function __from_sys( of D )( readonly time as std.time.BasicTimePoint( of std.time.SystemClock, D ), Clock as Type const ) as std.time.BasicTimePoint( of Clock, std.refl.typeof( std.refl.value( std.time.BasicTimePoint( of std.time.SystemClock, D ) ) - Clock.epoch ) ) where std.time.__has_only_epoch( Clock )
		return std.time.BasicTimePoint( of Clock, std.refl.typeof( time - Clock.epoch ) )( time - Clock.epoch )
	endfunction

	' The same time of another clock.  Each has a to_sys( ) and from_sys( ), or a
	' to_utc( ) and from_utc( ), as a class of the program's own can.  One that is
	' always as far from the SystemClock needs only a const epoch: when its times
	' are 0, as a time of the SystemClock
	function clock_cast( of Clock, D )( readonly time as std.time.BasicTimePoint( of Clock, D ), Dest as Type const ) as std.time.BasicTimePoint( of Clock, D ) where Clock is Dest
		return time
	endfunction

	function clock_cast( of D )( readonly time as std.time.BasicTimePoint( of std.time.SystemClock, D ), Dest as Type const ) as std.refl.typeof( std.time.__from_sys( std.refl.value( std.time.BasicTimePoint( of std.time.SystemClock, D ) ), Dest ) ) where not Dest is std.time.SystemClock and std.time.__has_sys( Dest )
		return std.time.__from_sys( time, Dest )
	endfunction

	function clock_cast( of D )( readonly time as std.time.BasicTimePoint( of std.time.SystemClock, D ), Dest as Type const ) as std.refl.typeof( Dest( ).from_utc( std.time.UtcClock( ).from_sys( std.refl.value( std.time.BasicTimePoint( of std.time.SystemClock, D ) ) ) ) ) where not std.time.__has_sys( Dest ) and std.time.__has_utc( Dest )
		return Dest( ).from_utc( std.time.UtcClock( ).from_sys( time ) )
	endfunction

	function clock_cast( of D )( readonly time as std.time.BasicTimePoint( of std.time.UtcClock, D ), Dest as Type const ) as std.refl.typeof( Dest( ).from_utc( std.refl.value( std.time.BasicTimePoint( of std.time.UtcClock, D ) ) ) ) where not Dest is std.time.UtcClock and std.time.__has_utc( Dest )
		return Dest( ).from_utc( time )
	endfunction

	function clock_cast( of D )( readonly time as std.time.BasicTimePoint( of std.time.UtcClock, D ), Dest as Type const ) as std.refl.typeof( std.time.clock_cast( std.time.UtcClock( ).to_sys( std.refl.value( std.time.BasicTimePoint( of std.time.UtcClock, D ) ) ), Dest ) ) where not std.time.__has_utc( Dest ) and std.time.__has_sys( Dest )
		return std.time.clock_cast( std.time.__to_sys( time ), Dest )
	endfunction

	' From the other clocks, by way of the SystemClock when both know it
	function clock_cast( of Clock, D )( readonly time as std.time.BasicTimePoint( of Clock, D ), Dest as Type const ) as std.refl.typeof( std.time.clock_cast( std.time.__to_sys( std.refl.value( std.time.BasicTimePoint( of Clock, D ) ) ), Dest ) ) where not Clock is Dest and not Clock is std.time.SystemClock and not Clock is std.time.UtcClock and std.time.__has_sys( Clock ) and ( std.time.__has_sys( Dest ) or std.time.__has_utc( Dest ) )
		return std.time.clock_cast( std.time.__to_sys( time ), Dest )
	endfunction

	function clock_cast( of Clock, D )( readonly time as std.time.BasicTimePoint( of Clock, D ), Dest as Type const ) as std.refl.typeof( std.time.clock_cast( Clock( ).to_utc( std.refl.value( std.time.BasicTimePoint( of Clock, D ) ) ), Dest ) ) where not Clock is Dest and not Clock is std.time.SystemClock and not Clock is std.time.UtcClock and not std.time.__has_sys( Clock ) and std.time.__has_utc( Clock ) and ( std.time.__has_sys( Dest ) or std.time.__has_utc( Dest ) )
		return std.time.clock_cast( Clock( ).to_utc( time ), Dest )
	endfunction

	alias TimePoint = std.time.BasicTimePoint( of std.time.SystemClock, std.time.Duration )
	alias Instant = std.time.BasicTimePoint( of std.time.SteadyClock, std.time.Duration )
	alias SysSeconds = std.time.BasicTimePoint( of std.time.SystemClock, std.time.Seconds )
	alias SysDays = std.time.BasicTimePoint( of std.time.SystemClock, std.time.Days )
	alias UtcSeconds = std.time.BasicTimePoint( of std.time.UtcClock, std.time.Seconds )
	alias TaiSeconds = std.time.BasicTimePoint( of std.time.TaiClock, std.time.Seconds )
	alias GpsSeconds = std.time.BasicTimePoint( of std.time.GpsClock, std.time.Seconds )
	alias LocalSeconds = std.time.BasicTimePoint( of std.time.LocalClock, std.time.Seconds )
	alias LocalDays = std.time.BasicTimePoint( of std.time.LocalClock, std.time.Days )

	' A length of time as hours, minutes, seconds and the rest, such as a time of
	' day
	class HhMmSs( of D )
		private var whole as D

		function HhMmSs( )
		endfunction

		function HhMmSs( readonly time as D )
			whole = time
		endfunction

		function is_negative( ) as Boolean
			return whole.count( ) < ( 0 as D.Rep )
		endfunction

		function hours( ) as std.time.Hours
			return whole.abs( ).floor( std.time.Hours )
		endfunction

		function minutes( ) as std.time.Minutes
			return std.time.Minutes( whole.abs( ).floor( std.time.Minutes ).count( ) % 60 )
		endfunction

		function seconds( ) as std.time.Seconds
			return std.time.Seconds( whole.abs( ).floor( std.time.Seconds ).count( ) % 60 )
		endfunction

		' What is left after the seconds, less than one, in the largest power of 10
		' that shows a D exactly, or in microseconds when none does
		function subseconds( ) as std.time.BasicDuration( of D.Rep, std.Ratio( of 1, __SecondParts( D.Period.Num, D.Period.Den ) ) )
			var size = whole.abs( ).cast( std.time.BasicDuration( of D.Rep, std.Ratio( of 1, __SecondParts( D.Period.Num, D.Period.Den ) ) ) )
			return size - size.floor( std.time.Seconds ).cast( std.time.BasicDuration( of D.Rep, std.Ratio( of 1, __SecondParts( D.Period.Num, D.Period.Den ) ) ) )
		endfunction

		' All of it, in the unit of subseconds( )
		function to_duration( ) as std.time.BasicDuration( of D.Rep, std.Ratio( of 1, __SecondParts( D.Period.Num, D.Period.Den ) ) )
			return whole.cast( std.time.BasicDuration( of D.Rep, std.Ratio( of 1, __SecondParts( D.Period.Num, D.Period.Den ) ) ) )
		endfunction

		' The part of a second after the point, with it, such as .789, or ""
		private function decimals( ) as String
			var text = ""
			' Worked out while compiling, as it takes long for each time
			const shown = __SecondParts( D.Period.Num, D.Period.Den )
			var decimals = __ZerosOf( shown )
			if decimals > 0 then
				var parts = shown as Int128
				' Without what both have, so that as little as can be is multiplied
				const both = std.math.gcd( shown, D.Period.Den )
				var size = whole.abs( ).count( ) as Int128 * ( D.Period.Num as Int128 ) * ( ( shown / both ) as Int128 ) / ( ( D.Period.Den / both ) as Int128 )
				var digits = ( size % parts ) as String
				text.append( "." )
				for n = digits.size( ) to decimals
					text.append( "0" )
				next
				text.append( digits )
			endif
			return text
		endfunction

		function __Fill( fields as __TimeFields mutable )
			if __is_float( D.Rep ) then
				std.time.HhMmSs( of std.time.Duration )( whole.cast( std.time.Duration ) ).__Fill( fields )
				return
			else
				fields.negative = is_negative( )
				fields.hours = hours( ).count( )
				fields.minutes = minutes( ).count( )
				fields.seconds = seconds( ).count( )
				fields.decimals = decimals( )
			endif
		endfunction

		' As a pattern of % and letters says, such as %H:%M
		function format( readonly pattern as String ) as String
			var fields = __TimeFields( )
			__Fill( fields )
			return __FormatTime( fields, __letters, pattern )
		endfunction

		const __letters = "HIMprRSTX"

		function __Decimals( ) as Int64
			return __DecimalsOf( D.Rep, D.Period )
		endfunction

		function __Take( readonly parsed as __ParsedTime ) as Boolean
			return whole.__Take( parsed )
		endfunction

		' Such as 12:34:56.789, with as many decimals as show every D
		operator as String
			if __is_float( D.Rep ) then
				return std.time.HhMmSs( of std.time.Duration )( whole.cast( std.time.Duration ) ) as String
			endif
			var text = __Digits( hours( ).count( ), 2 ) + ":" + __Digits( minutes( ).count( ), 2 ) + ":" + __Digits( seconds( ).count( ), 2 )
			text.append( decimals( ) )
			if is_negative( ) then
				return "-" + text
			endif
			return text
		endoperator
	endclass

	' The part of a time since an epoch that is after the start of its day
	function __TimeOfDay( of D )( readonly since as D, readonly days as std.time.Days ) as std.time.HhMmSs( of std.refl.typeof( std.refl.value( D ) - std.refl.value( D ) ) )
		alias Part = std.refl.typeof( std.refl.value( D ) - std.refl.value( D ) )
		alias Same = std.time.BasicDuration( of D.Rep, D.Period )
		if days.count( ) < 0 then
			' The first day can start before the first time that fits, so this counts
			' back from the start of the day after
			var one = std.time.Days( 1 )
			return std.time.HhMmSs( of Part )( since - ( days + one ).cast( Same ) + one.cast( Same ) )
		endif
		return std.time.HhMmSs( of Part )( since - days.cast( Same ) )
	endfunction

	' What parse did
	class ParseResult
		private var parsed = false
		private var units = 0
		private var minutes = 0 as Int64
		private var name = ""

		function ParseResult( )
		endfunction

		function ParseResult( parsed as Boolean, count as Int64, offset as Int64, readonly zone as String )
			self.parsed = parsed
			units = count
			if offset <> __not_read then
				minutes = offset
			endif
			name = zone
		endfunction

		function ok( ) as Boolean
			return parsed
		endfunction

		' How many elements were read, from start on.  0 when not ok( )
		function count( ) as Int64
			return units
		endfunction

		' How far ahead of UTC the text says that its time is
		function offset( ) as std.time.Minutes
			return std.time.Minutes( minutes )
		endfunction

		' What %Z read, or ""
		function zone( ) as String
			return name
		endfunction
	endclass

	' Reads a date or time that starts at start, as pattern says, into value, which
	' is only changed when the result is ok( ).  Text after what the pattern says
	' is left: count( ) tells how much was read
	function parse( readonly units, pattern as String const, value mutable, start as Int64 = 0 ) as std.time.ParseResult where std.refl.is_valid( value.__Decimals( ) ) and std.refl.is_valid( units[0] as UInt8 )
		if std.refl.can_evaluate( pattern ) then
			const checked = __CheckPattern( pattern )
		else
			var problem = std.__PatternProblem( pattern, "*", true )
			if problem <> "" then
				precondition_violation( problem )
			endif
		endif
		if start < 0 or start > units.size( ) then
			__start_violation( start, units.size( ) )
		endif
		var at = start
		var parsed = __ParsedTime( )
		var good = false
		if std.refl.can_evaluate( pattern ) then
			const steps = __StepsOf( pattern )
			good = std.optimization.inline( __ReadSteps( units, at, steps, value.__Decimals( ), parsed ) )
		else
			good = __ReadTime( units, at, pattern, value.__Decimals( ), parsed )
		endif
		if not good then
			return std.time.ParseResult( )
		endif
		' Only UTC with its leap seconds has a second 60
		if parsed.second = 60 and not std.refl.is_valid( value.__TakesLeaps( ) ) then
			return std.time.ParseResult( )
		endif
		if not parsed.resolve( ) or not value.__Take( parsed ) then
			return std.time.ParseResult( )
		endif
		return std.time.ParseResult( true, at - start, parsed.offset, parsed.zone )
	endfunction

	' Same as parse, for callers that have already checked pattern with
	' std.__PatternProblem
	function __parse_checked( readonly units, readonly pattern as String, value mutable, start as Int64 = 0 ) as std.time.ParseResult where std.refl.is_valid( value.__Decimals( ) ) and std.refl.is_valid( units[0] as UInt8 )
		if start < 0 or start > units.size( ) then
			__start_violation( start, units.size( ) )
		endif
		var at = start
		var parsed = __ParsedTime( )
		if not __ReadTime( units, at, pattern, value.__Decimals( ), parsed ) then
			return std.time.ParseResult( )
		endif
		' Only UTC with its leap seconds has a second 60
		if parsed.second = 60 and not std.refl.is_valid( value.__TakesLeaps( ) ) then
			return std.time.ParseResult( )
		endif
		if not parsed.resolve( ) or not value.__Take( parsed ) then
			return std.time.ParseResult( )
		endif
		return std.time.ParseResult( true, at - start, parsed.offset, parsed.zone )
	endfunction

	' start and the count are in Chars
	function parse( readonly text as String, pattern as String const, value mutable, start as Int64 = 0 ) as std.time.ParseResult where std.refl.is_valid( value.__Decimals( ) )
		var bytes = std.as_bytes( text )
		if bytes.size( ) = text.size( ) then
			return std.time.parse( bytes, pattern, value, start )
		endif
		var units = text.code_units( )
		if start < 0 or start > text.size( ) then
			__start_violation( start, text.size( ) )
		endif
		var first = 0
		for n = 0 to start
			first = first + text[n].code_units( ).size( )
		next
		var result = std.time.parse( units, pattern, value, first )
		if not result.ok( ) then
			return result
		endif
		return std.time.ParseResult( true, String( units.slice( first, result.count( ) ) ).size( ), result.offset( ).count( ), result.zone( ) )
	endfunction

	' Reads all of the text as an ISO 8601 date, or date and time, into value,
	' which is only changed when the result is ok( ): 2024-02-29,
	' 2024-02-29T12:34:56.789Z, 20240229T1234+0100
	function parse_iso8601( readonly units, value mutable ) as std.time.ParseResult where std.refl.is_valid( value.__Decimals( ) ) and std.refl.is_valid( units[0] as UInt8 )
		var parsed = __ParsedTime( )
		if not __ReadIso( units, parsed ) or not value.__Take( parsed ) then
			return std.time.ParseResult( )
		endif
		return std.time.ParseResult( true, units.size( ), parsed.offset, "" )
	endfunction

	function parse_iso8601( readonly text as String, value mutable ) as std.time.ParseResult where std.refl.is_valid( value.__Decimals( ) )
		return std.time.parse_iso8601( std.as_bytes( text ), value )
	endfunction

	' With no pattern, the text is ISO 8601, and all of it is read, as
	' parse_iso8601 does
	function parse( readonly units, value mutable ) as std.time.ParseResult where std.refl.is_valid( value.__Decimals( ) ) and std.refl.is_valid( units[0] as UInt8 )
		return std.time.parse_iso8601( units, value )
	endfunction

	function parse( readonly text as String, value mutable ) as std.time.ParseResult where std.refl.is_valid( value.__Decimals( ) )
		return std.time.parse_iso8601( text, value )
	endfunction

	function seconds( count as Int64 ) as std.time.Duration
		return std.time.Duration( count * 1000000000 )
	endfunction

	function seconds( count as Float64 ) as std.time.Duration
		return std.time.Duration( ( count * 1000000000.0 ) as Int64 )
	endfunction

	function milliseconds( count as Int64 ) as std.time.Duration
		return std.time.Duration( count * 1000000 )
	endfunction

	function microseconds( count as Int64 ) as std.time.Duration
		return std.time.Duration( count * 1000 )
	endfunction

	' The time of the SteadyClock, or of any class with a now( )
	function now( ) as std.time.Instant
		return std.time.SteadyClock( ).now( )
	endfunction

	function now( Clock as Type const ) as std.refl.typeof( Clock( ).now( ) )
		return Clock( ).now( )
	endfunction

	' Does nothing for at least that long
	unsafe function sleep( of R, P )( time as std.time.BasicDuration( of R, P ) )
		__TokenSleep( __AddressHandle( 0 ), time.ceil( std.time.Duration ).count( ) )
	endfunction
endnamespace

' Of two lengths of time in different units, both are first counted in the
' largest unit that loses nothing
operator +( of R1, P1, R2, P2 )( lhs as std.time.BasicDuration( of R1, P1 ), rhs as std.time.BasicDuration( of R2, P2 ) ) precedence 4 where std.refl.is_valid( __CommonTime( lhs, rhs ) )
	alias Common = std.refl.typeof( __CommonTime( lhs, rhs ) )
	return Common( lhs.cast( Common ).count( ) + rhs.cast( Common ).count( ) )
endoperator

operator -( of R1, P1, R2, P2 )( lhs as std.time.BasicDuration( of R1, P1 ), rhs as std.time.BasicDuration( of R2, P2 ) ) precedence 4 where std.refl.is_valid( __CommonTime( lhs, rhs ) )
	alias Common = std.refl.typeof( __CommonTime( lhs, rhs ) )
	return Common( lhs.cast( Common ).count( ) - rhs.cast( Common ).count( ) )
endoperator

operator %( of R1, P1, R2, P2 )( lhs as std.time.BasicDuration( of R1, P1 ), rhs as std.time.BasicDuration( of R2, P2 ) ) precedence 3 where std.refl.is_valid( __CommonTime( lhs, rhs ) )
	alias Common = std.refl.typeof( __CommonTime( lhs, rhs ) )
	return Common( lhs.cast( Common ).count( ) % rhs.cast( Common ).count( ) )
endoperator

' How many times one fits in the other
operator /( of R1, P1, R2, P2 )( lhs as std.time.BasicDuration( of R1, P1 ), rhs as std.time.BasicDuration( of R2, P2 ) ) precedence 3 where std.refl.is_valid( __CommonTime( lhs, rhs ) )
	alias Common = std.refl.typeof( __CommonTime( lhs, rhs ) )
	return lhs.cast( Common ).count( ) / rhs.cast( Common ).count( )
endoperator

operator *( of R, P )( lhs as std.time.BasicDuration( of R, P ), readonly rhs as R ) precedence 3 as std.time.BasicDuration( of R, P )
	return std.time.BasicDuration( of R, P )( lhs.count( ) * rhs )
endoperator

operator *( of R, P )( readonly lhs as R, rhs as std.time.BasicDuration( of R, P ) ) precedence 3 as std.time.BasicDuration( of R, P )
	return std.time.BasicDuration( of R, P )( lhs * rhs.count( ) )
endoperator

operator /( of R, P )( lhs as std.time.BasicDuration( of R, P ), readonly rhs as R ) precedence 3 as std.time.BasicDuration( of R, P )
	return std.time.BasicDuration( of R, P )( lhs.count( ) / rhs )
endoperator

operator -( of R, P )( time as std.time.BasicDuration( of R, P ) ) precedence 2 as std.time.BasicDuration( of R, P )
	return std.time.BasicDuration( of R, P )( -time.count( ) )
endoperator

operator =( of R1, P1, R2, P2 )( lhs as std.time.BasicDuration( of R1, P1 ), rhs as std.time.BasicDuration( of R2, P2 ) ) precedence 10 as Boolean where std.refl.is_valid( __CommonTime( lhs, rhs ) )
	alias Common = std.refl.typeof( __CommonTime( lhs, rhs ) )
	return lhs.cast( Common ).count( ) = rhs.cast( Common ).count( )
endoperator

operator <>( of R1, P1, R2, P2 )( lhs as std.time.BasicDuration( of R1, P1 ), rhs as std.time.BasicDuration( of R2, P2 ) ) precedence 10 as Boolean where std.refl.is_valid( __CommonTime( lhs, rhs ) )
	alias Common = std.refl.typeof( __CommonTime( lhs, rhs ) )
	return lhs.cast( Common ).count( ) <> rhs.cast( Common ).count( )
endoperator

operator <( of R1, P1, R2, P2 )( lhs as std.time.BasicDuration( of R1, P1 ), rhs as std.time.BasicDuration( of R2, P2 ) ) precedence 10 as Boolean where std.refl.is_valid( __CommonTime( lhs, rhs ) )
	alias Common = std.refl.typeof( __CommonTime( lhs, rhs ) )
	return lhs.cast( Common ).count( ) < rhs.cast( Common ).count( )
endoperator

operator <=( of R1, P1, R2, P2 )( lhs as std.time.BasicDuration( of R1, P1 ), rhs as std.time.BasicDuration( of R2, P2 ) ) precedence 10 as Boolean where std.refl.is_valid( __CommonTime( lhs, rhs ) )
	alias Common = std.refl.typeof( __CommonTime( lhs, rhs ) )
	return lhs.cast( Common ).count( ) <= rhs.cast( Common ).count( )
endoperator

operator >( of R1, P1, R2, P2 )( lhs as std.time.BasicDuration( of R1, P1 ), rhs as std.time.BasicDuration( of R2, P2 ) ) precedence 10 as Boolean where std.refl.is_valid( __CommonTime( lhs, rhs ) )
	alias Common = std.refl.typeof( __CommonTime( lhs, rhs ) )
	return lhs.cast( Common ).count( ) > rhs.cast( Common ).count( )
endoperator

operator >=( of R1, P1, R2, P2 )( lhs as std.time.BasicDuration( of R1, P1 ), rhs as std.time.BasicDuration( of R2, P2 ) ) precedence 10 as Boolean where std.refl.is_valid( __CommonTime( lhs, rhs ) )
	alias Common = std.refl.typeof( __CommonTime( lhs, rhs ) )
	return lhs.cast( Common ).count( ) >= rhs.cast( Common ).count( )
endoperator

' The time between two times of a clock
operator -( of C, D, E )( lhs as std.time.BasicTimePoint( of C, D ), rhs as std.time.BasicTimePoint( of C, E ) ) precedence 4 as std.refl.typeof( std.refl.value( D ) - std.refl.value( E ) ) where std.refl.is_valid( __CommonTime( std.refl.value( D ), std.refl.value( E ) ) )
	return lhs.time_since_epoch( ) - rhs.time_since_epoch( )
endoperator

operator +( of C, D, R, P )( lhs as std.time.BasicTimePoint( of C, D ), readonly rhs as std.time.BasicDuration( of R, P ) ) precedence 4 as std.time.BasicTimePoint( of C, std.refl.typeof( __CommonTime( std.refl.value( D ), std.time.BasicDuration( of R, P )( ) ) ) ) where std.refl.is_valid( __CommonTime( std.refl.value( D ), std.time.BasicDuration( of R, P )( ) ) )
	return std.time.BasicTimePoint( of C, std.refl.typeof( __CommonTime( std.refl.value( D ), std.time.BasicDuration( of R, P )( ) ) ) )( lhs.time_since_epoch( ) + rhs )
endoperator

operator -( of C, D, R, P )( lhs as std.time.BasicTimePoint( of C, D ), readonly rhs as std.time.BasicDuration( of R, P ) ) precedence 4 as std.time.BasicTimePoint( of C, std.refl.typeof( __CommonTime( std.refl.value( D ), std.time.BasicDuration( of R, P )( ) ) ) ) where std.refl.is_valid( __CommonTime( std.refl.value( D ), std.time.BasicDuration( of R, P )( ) ) )
	return std.time.BasicTimePoint( of C, std.refl.typeof( __CommonTime( std.refl.value( D ), std.time.BasicDuration( of R, P )( ) ) ) )( lhs.time_since_epoch( ) - rhs )
endoperator

operator +( of C, D, R, P )( readonly lhs as std.time.BasicDuration( of R, P ), readonly rhs as std.time.BasicTimePoint( of C, D ) ) precedence 4 as std.time.BasicTimePoint( of C, std.refl.typeof( __CommonTime( std.refl.value( D ), std.time.BasicDuration( of R, P )( ) ) ) ) where std.refl.is_valid( __CommonTime( std.refl.value( D ), std.time.BasicDuration( of R, P )( ) ) )
	return rhs + lhs
endoperator

operator =( of C, D, E )( lhs as std.time.BasicTimePoint( of C, D ), rhs as std.time.BasicTimePoint( of C, E ) ) precedence 10 as Boolean where std.refl.is_valid( __CommonTime( std.refl.value( D ), std.refl.value( E ) ) )
	return lhs.time_since_epoch( ) = rhs.time_since_epoch( )
endoperator

operator <>( of C, D, E )( lhs as std.time.BasicTimePoint( of C, D ), rhs as std.time.BasicTimePoint( of C, E ) ) precedence 10 as Boolean where std.refl.is_valid( __CommonTime( std.refl.value( D ), std.refl.value( E ) ) )
	return lhs.time_since_epoch( ) <> rhs.time_since_epoch( )
endoperator

operator <( of C, D, E )( lhs as std.time.BasicTimePoint( of C, D ), rhs as std.time.BasicTimePoint( of C, E ) ) precedence 10 as Boolean where std.refl.is_valid( __CommonTime( std.refl.value( D ), std.refl.value( E ) ) )
	return lhs.time_since_epoch( ) < rhs.time_since_epoch( )
endoperator

operator <=( of C, D, E )( lhs as std.time.BasicTimePoint( of C, D ), rhs as std.time.BasicTimePoint( of C, E ) ) precedence 10 as Boolean where std.refl.is_valid( __CommonTime( std.refl.value( D ), std.refl.value( E ) ) )
	return lhs.time_since_epoch( ) <= rhs.time_since_epoch( )
endoperator

operator >( of C, D, E )( lhs as std.time.BasicTimePoint( of C, D ), rhs as std.time.BasicTimePoint( of C, E ) ) precedence 10 as Boolean where std.refl.is_valid( __CommonTime( std.refl.value( D ), std.refl.value( E ) ) )
	return lhs.time_since_epoch( ) > rhs.time_since_epoch( )
endoperator

operator >=( of C, D, E )( lhs as std.time.BasicTimePoint( of C, D ), rhs as std.time.BasicTimePoint( of C, E ) ) precedence 10 as Boolean where std.refl.is_valid( __CommonTime( std.refl.value( D ), std.refl.value( E ) ) )
	return lhs.time_since_epoch( ) >= rhs.time_since_epoch( )
endoperator

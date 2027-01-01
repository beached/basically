# Time, Calendar, and Time Zones

[← Back to README](../readme.md)

## Contents

- [Time](#time)
  - [Units of Time](#units-of-time)
  - [Clocks and Time Points](#clocks-and-time-points)
- [Calendar](#calendar)
- [Patterns for Dates and Times](#patterns-for-dates-and-times)
- [Time Zones](#time-zones)
  - [RFC 9557](#rfc-9557)

---

## Time
After `import std.time`, `std.time.now( )` is the time of a clock that never goes back, to measure how long something takes

```basic
import std.time

function Main( ) as Int32
	var start = std.time.now( )
	std.time.sleep( std.time.milliseconds( 20 ) )
	std.io.println( "took {}", std.time.now( ) - start )     ' such as took 20.071ms
	return 0
endfunction
```

* A length of time is a `std.time.Duration`, from `std.time.seconds( 1.5 )`, `std.time.milliseconds( 20 )`, `std.time.microseconds( 5 )` or `std.time.Duration( nanoseconds )`.  `d.nanoseconds( )` and `d.seconds( )` give it as an `Int64` and a `Float64`
* `now( )` gives a `std.time.Instant`, a [time point](#clocks-and-time-points).  The difference of two is a `Duration`, and any length of time can be added to or taken from one
* As text, a `Duration` is in the largest unit it has one of, `s`, `ms`, `us` or `ns`, with up to 3 decimals.  Others are their count and unit, such as `90min`
* `std.time.sleep( time )` waits at least that long, for a length of time in any unit

### Units of Time
`Duration` is an alias of `std.time.BasicDuration( of Int64, std.Nano )`.  As in C++'s `std::chrono`, a `BasicDuration( of Rep, Period )` counts with a `Rep` in units of `Period` seconds, and a `Period` is a `std.Ratio( of Num, Den )`:

```basic
import std.time

alias Frames = std.time.BasicDuration( of Int64, std.Ratio( of 1, 60 ) )
alias FloatSeconds = std.time.BasicDuration( of Float64, std.One )

function Main( ) as Int32
	var total = std.time.Hours( 1 ) + std.time.Minutes( 1 )
	std.io.println( "{} {}", total, total as std.time.Seconds )                 ' 61min 3660s
	std.io.println( "{}", std.time.Milliseconds( 1600 ).round( std.time.Seconds ) )  ' 2s
	std.io.println( "{}", Frames( 90 ) as FloatSeconds )                        ' 1.5s
	return 0
endfunction
```

* `std.time` has `Nanoseconds`, `Microseconds`, `Milliseconds`, `Seconds`, `Minutes`, `Hours`, `Days` and `Weeks`, which count with an `Int64`.  A day is always 24 hours.  `Months` and `Years` are the average length of one.  The functions with lowercase names give a `Duration`
* `std.Ratio` needs no import.  It has the names `std.Nano`, `Micro`, `Milli`, `Centi`, `Deci`, `One`, `Deca`, `Hecto`, `Kilo`, `Mega` and `Giga`
* `d.count( )` is the number of units, and `d.abs( )` its absolute value
* `d as Type` converts when nothing can be lost: to a unit that divides the old one, or to a floating point `Rep`.  Anything else is a compile error.  `d.cast( Type )` drops the part that does not fit, and `floor`, `ceil` and `round` choose which way.  `round` takes halves to the even number
* Unary `-`, binary `+`, `-`, `%`, `/` and the comparisons work on different units, first counting both in the largest unit that loses nothing, which is the result's.  A length of time divided by another is a number.  `*` and `/` also take a number of the `Rep`'s type
* An integer and a floating point `Rep` do not mix without `as`, like the numbers themselves

### Clocks and Time Points
A `std.time.BasicTimePoint( of Clock, D )` is how long, a `D`, it has been since the `Clock`'s epoch:

| Name | Clock | Unit |
|---|---|---|
| `std.time.Instant` | `SteadyClock`, which never goes back.  Its epoch means nothing, so its times are only for comparing with others of the same run | `Duration` |
| `std.time.TimePoint` | `SystemClock`, the date and time in UTC since 1970, without leap seconds.  It can be set, so it can go back | `Duration` |
| `std.time.SysSeconds`, `SysDays` | `SystemClock` | `Seconds`, `Days` |
| `std.time.LocalSeconds`, `LocalDays` | `LocalClock`, for dates and times without a time zone.  It has no time of its own | `Seconds`, `Days` |
| `std.time.UtcSeconds` | `UtcClock`, UTC since 1970 with leap seconds, so that subtracting gives the time that passed | `Seconds` |
| `std.time.TaiSeconds` | `TaiClock`, atomic time since 1958.  It has no leap seconds | `Seconds` |
| `std.time.GpsSeconds` | `GpsClock`, GPS time since 6 January 1980.  It is always 19 seconds behind TAI | `Seconds` |

```basic
var now = std.time.now( std.time.SystemClock )
std.io.println( "{}", now )                              ' 2026-12-23 05:29:29.633150927
std.io.println( "{}", now.floor( std.time.Seconds ) )    ' 2026-12-23 05:29:29
var today = now.floor( std.time.Days )                   ' a SysDays
```

* `std.time.now( )` is the `SteadyClock`'s, and `std.time.now( Clock )` that of any class with a `now( )`
* `t.time_since_epoch( )` is its length of time.  `as`, `cast`, `floor`, `ceil` and `round` change the unit, as for a length of time
* Two times of the same clock can be compared and subtracted, in any units.  Those of different clocks do not mix
* `std.time.HhMmSs( of D )( time )` splits a length of time into `is_negative( )`, `hours( )`, `minutes( )`, `seconds( )`, `subseconds( )`, and `to_duration( )`.  As text it is `12:34:56.789`, with as many decimals as show every `D`

`std.time.clock_cast( t, Clock )` gives the same time of another clock:

```basic
var new_year = std.calendar.YearMonthDay( 2017, 1, 1 ) as std.time.SysDays
var utc = std.time.clock_cast( new_year, std.time.UtcClock )
std.io.println( "{}", utc - std.time.Seconds( 1 ) )                                    ' 2016-12-31 23:59:60
std.io.println( "{:%F %T %Z}", std.time.clock_cast( utc, std.time.TaiClock ) )         ' 2017-01-01 00:00:37 TAI
```

* It is for the `SystemClock`, `UtcClock`, `TaiClock` and `GpsClock`, and any class with a `to_sys( time )` and `from_sys( time )`, or a `to_utc( time )` and `from_utc( time )`.  Others, such as the `SteadyClock`, are a compile error
* The clocks that have a `now( )` name what it gives: `Clock.TimePoint`, and `Clock.Duration` for the difference of two.  `D` is `T.Duration` for a type parameter `T` that is a time
* A class whose clock is always as far from the `SystemClock` needs only a `const epoch`, the time of the `SystemClock` when its own times are 0:
  ```basic
  class MissionClock
    const epoch = std.time.SysDays( std.time.Days( 20000 ) )
  endclass
  ```
* The `SystemClock`, `UtcClock`, `TaiClock` and `GpsClock` have an `epoch` too.  Leap seconds make the distance between them change, so it is not enough to convert with.  TAI's is 1957-12-31 23:59:50, as 1958 began 10 seconds earlier in TAI than in UTC
* The `SystemClock` has no time for a leap second, so one becomes the last time before it
* A time that becomes UTC, TAI or GPS counts at least seconds, so `SysDays` become `UtcSeconds`
* `std.time.leap_seconds( )` returns an array of `std.time.LeapSecond` (`date` and `value`), and `std.time.leap_second_info( utc )` returns a `std.time.LeapSecondInfo` with `is_leap_second` and `elapsed`.  Those known when the compiler was made are built in, and newer ones come from the system's time zone database
* When read, second `60` of a `UtcClock`'s time has to be a real leap second

## Calendar
After `import std.calendar`, dates are made, compared and counted as in C++'s `std::chrono`, which came from Howard Hinnant's [date](https://github.com/HowardHinnant/date) library:

```basic
import std.calendar
import std.time

alias cal = std.calendar

function Main( ) as Int32
	var date = cal.YearMonthDay( 2024, 1, 31 )
	var next_month = date + std.time.Months( 1 )
	std.io.println( "{} {}", next_month.ok( ), next_month )              ' false 2024-02-31 is not a valid date
	std.io.println( "{}", next_month as std.time.SysDays )               ' 2024-03-02
	var last = next_month.year( ) / next_month.month( ) / cal.last
	std.io.println( "{} {}", last, last as std.time.SysDays )            ' 2024/Feb/last 2024-02-29

	var days = date as std.time.SysDays + std.time.Days( 10 )
	std.io.println( "{} {}", cal.YearMonthDay( days ), cal.Weekday( days ) )       ' 2024-02-10 Sat
	std.io.println( "{}", ( cal.Thursday[4] / cal.November / 2024 ) as std.time.SysDays )  ' 2024-11-28
	return 0
endfunction
```

* `Year`, `Month`, `Day` and `Weekday` are made from a number, which `number( )` gives back.  `Year.is_leap( )` tells whether a year is a leap year.  The months and weekdays have names, `cal.January` and `cal.Sunday`.  A `Weekday` is 0 to 6 from Sunday, and `iso_number( )` is 1 to 7 from Monday
* Any numbers make a date.  `ok( )` tells whether it exists, so input is checked with it.  A number that is far out of range is only kept as one that is not valid
* `/` writes a date from a year, a month or a day: `cal.Year( 2024 ) / 2 / 29`, `cal.February / 29 / 2024` and `cal.Day( 29 ) / cal.February / 2024`.  The intermediate and composite types are `LastSpec`, `WeekdayIndexed`, `WeekdayLast`, `MonthDay`, `MonthDayLast`, `MonthWeekday`, `MonthWeekdayLast`, `YearMonth`, `YearMonthDay`, `YearMonthDayLast`, `YearMonthWeekday`, and `YearMonthWeekdayLast`
  * `cal.last` is the last day: `cal.February / cal.last / 2024`
  * `cal.Sunday[2]` is the second Sunday of a month and `cal.Sunday[cal.last]` the last
* A date as a `std.time.SysDays` or `std.time.LocalDays` is a count of days; `YearMonthDay` can be made from either, and `YearMonthWeekday` from `SysDays`.  Days are added to that, not to a date.  A day that its month does not have is counted on from the start of the month, so 2024-02-31 is 2024-03-02.  A year or month that is not valid is a precondition violation
* Adding `std.time.Months` or `Years` to a date changes only its month and year.  A `Month` and a `Weekday` go around: `cal.December + std.time.Months( 1 )` is `cal.January`
* The Gregorian calendar's rules are used for every year from -32767 to 32767

## Patterns for Dates and Times
The patterns of C++'s chrono, `%` and a letter each, write dates and times wherever there is a [format](stdlib.md#formatting), and `std.time.parse` reads them:

```basic
import std.calendar
import std.time

function Main( ) as Int32
	var date = std.calendar.YearMonthDay( 2024, 2, 29 )
	var time = date as std.time.SysDays + std.time.Seconds( 47655 )
	std.io.println( "{:%d %B %Y} [{:>12%a %H:%M}]", date, time )     ' 29 February 2024 [   Thu 13:14]
	std.io.println( "{:%FT%TZ}", time )                              ' 2024-02-29T13:14:15Z
	var text = time.format( "%c" )                                   ' Thu Feb 29 13:14:15 2024

	var result = std.time.parse( "1 Mar 2024, 9:30 pm", "%d %b %Y, %I:%M %p", time )
	std.io.println( "{} {} {}", result.ok( ), result.count( ), time )             ' true 19 2024-03-01 21:30:00
	std.io.println( "{}", std.time.parse( "31 Feb 2024", "%d %b %Y", date ).ok( ) )      ' false
	std.io.println( "{} {}", std.time.parse_iso8601( "2024-02-29T12:34:56+01:00", time ).ok( ), time )   ' true 2024-02-29 11:34:56
	return 0
endfunction
```

| Letters | Shown, and read |
|---|---|
| `%Y` `%y` `%C` | The year, its last two digits, and those before them |
| `%m` `%b` `%B` | The month as `02`, `Feb` and `February`.  `%h` is `%b` |
| `%d` `%e` `%j` | The day of the month as `09` and ` 9`, and of the year as `060`.  Of a length of time, `%j` is its whole days |
| `%a` `%A` `%u` `%w` | The weekday as `Thu` and `Thursday`, 1 to 7 from Monday, and 0 to 6 from Sunday |
| `%G` `%g` `%V` | The year, its last two digits, and the week in ISO 8601 |
| `%U` `%W` | The week of the year, from its first Sunday or Monday |
| `%H` `%I` `%p` | The hour of 24, of 12, and `AM` or `PM` |
| `%M` `%S` | The minutes, and the seconds with as many decimals as show the time's unit |
| `%F` `%T` `%R` | `%Y-%m-%d`, `%H:%M:%S` and `%H:%M` |
| `%D` `%r` `%c` `%x` `%X` | `%m/%d/%y`, `%I:%M:%S %p`, `%a %b %e %T %Y`, `%D` and `%T`.  When written, `%r`, `%c` and `%X` have whole seconds |
| `%z` `%Ez` `%Z` | The offset from UTC as `+0000` and `+00:00`, and the time zone's name.  Those of a `SystemClock`'s time are always UTC, `%Z` is `TAI` or `GPS` for those clocks, and a [zoned time](#time-zones) has its zone's |
| `%Q` `%q` | The count and unit of a length of time.  They are only written |
| `%n` `%t` `%%` | A new line, a tab and a `%`.  When read, `%n` is one whitespace, `%t` is one or none, and a space is any number |

* Names are always in English
* A letter that the value has nothing for, such as `%H` of a date, is a compile error when the format is known then, and otherwise a precondition violation.  So is the name of a month or weekday that is not valid when the program runs
* `t.format( pattern )` gives the text on its own
* `std.time.parse( text, pattern, value mutable, start = 0 ) as std.time.ParseResult` reads into `std.time` types and the `std.calendar` types that patterns populate (`Day`, `Month`, `Year`, `Weekday`, `MonthDay`, `YearMonth`, and `YearMonthDay`).  `text` is a `String`, `Char8[]` or `Byte[]`, so a [slice](arrays.md#slices) works too.  `value` is only changed when the result's `ok( )` is `true`
  * As with C++'s, text after what the pattern reads is left.  The result's `count( )` is how much was read
  * A date that does not exist, parts that do not agree, such as the wrong weekday, and a time that does not fit the type are not read
  * Numbers can have fewer digits than when written.  A width, as in `%5Y`, is the most to read
  * Decimals that the type cannot hold are left.  Smaller units that it cannot hold, such as the time of day for a `SysDays`, are dropped
  * With `%z`, a `SystemClock`'s time is changed to UTC and a `LocalClock`'s is not.  The result has the `offset( )`, and the `zone( )` that `%Z` read
* `std.time.parse_iso8601( text, value mutable )` reads all of `text` as an ISO 8601 date, or date and time, and is faster.  `std.time.parse( text, value mutable )`, with no pattern, is the same
  * Both are with separators, `2024-02-29T12:34:56.789+01:00`, or both without, `20240229T123456Z`.  The seconds, their decimals after a `.` or `,`, and the offset can be left out
  * `24:00` is the end of the day, and second `60` is the start of the next minute, except for a `UtcClock`
  * Dates by week or day of the year, and lengths of time such as `PT1H`, are not read

## Time Zones
After `import std.time_zone`, a time can be shown, or given, as the clocks of a place have it:

```basic
import std.calendar
import std.time
import std.time_zone

alias tz = std.time_zone

function Main( ) as Int32
	var new_york = tz.locate_zone( "America/New_York" )
	var start = std.calendar.YearMonthDay( 2024, 7, 5 ) as std.time.LocalDays + std.time.Hours( 9 )
	var meeting = tz.zoned_time( new_york, start )
	std.io.println( "{}", meeting )                                                ' 2024-07-05 09:00:00 EDT
	std.io.println( "{}", meeting.to_zone( tz.locate_zone( "Asia/Tokyo" ) ) )      ' 2024-07-05 22:00:00 JST
	std.io.println( "{:%F %R %z}", meeting )                                       ' 2024-07-05 09:00 -0400
	std.io.println( "{}", tz.zoned_time( tz.current_zone( ), std.time.now( std.time.SystemClock ) ) )
	return 0
endfunction
```

* `locate_zone( name )` gives a `TimeZone`, or throws an `std.ErrorType` when there is none of that name.  `current_zone( )` is the one the computer, or the environment variable `TZ`, is set to.  `TimeZone( )` is UTC, which needs no database.  `zone_names( )` has them all, and `database_version( )` says which release they are
* `zoned_time( zone, time )` returns a `BasicZonedTime( of D, Zone )` from a `SystemClock`'s time, or a `LocalClock`'s for what the clocks there show.  The result has a `sys_time( )`, `local_time( )`, `zone( )`, `info( )` and `to_zone( zone )`, compares with `=` and `<>` (as does `TimeZone`), and converts to both kinds of time with `as`
* `zone.to_local( time )` (and free function `std.time_zone.to_local( zone, time )`) converts a `SystemClock` time to a `LocalClock` time. When clocks go forward some local times never happen, and when they go back some happen twice.  `zoned_time`, `zone.to_sys( time [, choose] )`, and free function `std.time_zone.to_sys( zone, time [, choose] )` throw an `std.ErrorType` for these, unless there is a `Choose.earliest` or `Choose.latest` argument. For one that never happens, both give the time of the change
* `zone.info( time )` gives a `ZoneInfo`: the `offset` from UTC, `is_daylight` and `abbreviation`, and that they hold from `first` until just before `last`.  `zone.local_info( time )` (and free function `std.time_zone.local_info( zone, time )`) gives a `LocalInfo` whose `kind` (`LocalKind.once`, `LocalKind.never`, or `LocalKind.twice`) says how a local time occurs, with `ZoneInfo`s `before` and `after`
* `ZonedSeconds` and `ZonedTime` are the types with whole seconds and with nanoseconds.  A coarser time, such as a `SysDays`, becomes seconds
* Any class with a constructor that takes nothing, a `name( ) as String` and an `info( time as std.time.SysSeconds ) as std.time_zone.ZoneInfo` can be used as the zone of a `zoned_time`
* The zones are the system's, so they are updated with it.  Each is read when it is first used, and a program that does not use them has nothing of this in it.  A system without them, such as a small container, needs its package for them, often called `tzdata`

### RFC 9557

`std.time_zone.format_rfc9557( zoned )` gives the text of a `zoned_time` that keeps its zone, and `std.time_zone.parse_rfc9557( text, zoned mutable )` reads it into one of a `TimeZone`:

```basic
var text = std.time_zone.format_rfc9557( meeting )      ' 2024-07-05T09:00:00-04:00[America/New_York]
var again as std.time_zone.ZonedSeconds
var parsed = std.time_zone.parse_rfc9557( text, again )
```

* Writing: offsets have no seconds in this form. A zone whose offset had some, as most did before standard time, is written with the nearest minute and the local time that goes with it, so the time is not changed. A year before 0 or after 9999 throws an `std.ErrorType`
* Reading takes all of the text: a date, a time with seconds and any decimals, then `Z` or an offset, then the zone in brackets, which there has to be
  * The offset has to be the one that the zone has at that time, to the minute. It can differ when the zone's rules change after a future time was written, and then the text is not read
  * `Z` and `-00:00` give the time in UTC, and the zone gives the offset
  * Tags after the zone, such as `[u-ca=hebrew]`, are passed over. One marked `!` is not, so the text is not read, unless it is `u-ca` with `iso8601` or `gregory`. A tag whose key starts with `_` is not read
  * An offset in place of the zone, `[+01:00]`, is not read
* The text can also be given as its bytes, a `View( of Byte[] )`

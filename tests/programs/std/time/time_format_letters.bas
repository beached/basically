' EXPECT: exit 0
' OUTPUT: Sun Aug 31 00:29:15 +0000 2014
' OUTPUT: Thu Jan 01 00:00:05 +00:00 1970
' OUTPUT: Aug Aug 0099-08-31 %
' OUTPUT: 15.250
' The letters of a pattern that a date is usually written with, and one with a
' modifier, which is checked the long way
import std.calendar
import std.time

function Main( ) as Int32
	var at = std.time.SysSeconds( std.time.Seconds( 1409444955 ) )
	std.io.println( at.format( "%a %b %d %H:%M:%S %z %Y" ) )
	var early = std.time.SysSeconds( std.time.Seconds( 5 ) )
	std.io.println( early.format( "%a %b %d %H:%M:%S %Ez %Y" ) )
	var old = std.calendar.YearMonthDay( std.calendar.Year( 99 ), std.calendar.Month( 8 ), std.calendar.Day( 31 ) )
	std.io.println( ( old as std.time.SysDays ).format( "%b %h %F %%" ) )
	var fine = std.time.BasicTimePoint( of std.time.SystemClock, std.time.Milliseconds )( std.time.Milliseconds( 1409444955250 ) )
	std.io.println( fine.format( "%S" ) )
	return 0
endfunction

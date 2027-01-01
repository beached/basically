' EXPECT: exit 0
' Members of durations, time points, times of day and time zones
import std.time
import std.time_zone
import std.calendar

alias t = std.time
alias tz = std.time_zone
alias SysSeconds = std.time.BasicTimePoint( of std.time.SystemClock, std.time.Seconds )
alias LocalSeconds = std.time.BasicTimePoint( of std.time.LocalClock, std.time.Seconds )

function Main( ) as Int32
	if t.Seconds( 2 ).nanoseconds( ) <> 2000000000 then
		return 1
	endif

	readonly var point = SysSeconds( t.Seconds( 90 ) )
	if point.cast( t.Minutes ).time_since_epoch( ).count( ) <> 1 then
		return 2
	endif
	if point.ceil( t.Minutes ).time_since_epoch( ).count( ) <> 2 or point.round( t.Minutes ).time_since_epoch( ).count( ) <> 2 then
		return 3
	endif
	if ( t.Seconds( 1 ) + point ).time_since_epoch( ).count( ) <> 91 or not ( point <= point ) then
		return 4
	endif

	var day_time as t.HhMmSs( of t.Seconds )
	if not t.parse( "12:34:56", "%H:%M:%S", day_time ).ok( ) or day_time.minutes( ).count( ) <> 34 then
		return 11
	endif

	readonly var zone = tz.locate_zone( "Asia/Kolkata" )
	readonly var sys = SysSeconds( t.Seconds( 0 ) )
	readonly var local = zone.to_local( sys )
	if local.time_since_epoch( ).count( ) <> 19800 then
		return 20
	endif
	if zone.to_sys( local ) <> sys or zone.to_sys( local, tz.Choose.earliest ) <> sys then
		return 21
	endif
	return 0
endfunction

' import std.time_zone: the time of day in places, with the zones of the system's
' database.  The design is that of C++'s std::chrono
import std.time

declare function __ZoneFind lib "basically_runtime" alias "basically_zone_find" ( name as CString, zone as Handle mutable ) as Int32
declare function __ZoneCurrent lib "basically_runtime" alias "basically_zone_current" ( zone as Handle mutable ) as Int32
declare function __ZoneName lib "basically_runtime" alias "basically_zone_name" ( zone as Handle, units as Char8[] mutable, capacity as Int64 ) as Int64
declare function __ZoneInfo lib "basically_runtime" alias "basically_zone_info" ( zone as Handle, time as Int64, first as Int64 mutable, last as Int64 mutable, offset as Int64 mutable, is_daylight as Int64 mutable, units as Char8[] mutable, capacity as Int64 ) as Int64
declare function __ZoneNameAt lib "basically_runtime" alias "basically_zone_name_at" ( index as Int64, units as Char8[] mutable, capacity as Int64 ) as Int64
declare function __ZoneVersion lib "basically_runtime" alias "basically_zone_version" ( units as Char8[] mutable, capacity as Int64 ) as Int64

' The first count of units, which are ASCII
function __ZoneText( readonly units as Char8[], count as Int64 ) as String
	return String( units.slice( 0, count ) )
endfunction

function __ZoneProblem( status as Int32, readonly name as String )
	if status = 1 as Int32 then
		throw ErrorType( "There is no time zone " + name )
	endif
	if status <> 0 as Int32 then
		throw ErrorType( "The system has no time zone database" )
	endif
endfunction

namespace std.time_zone
	' Which time to use for a local time that happens twice, as when clocks go
	' back
	enum Choose as UInt8
		earliest
		latest
	endenum

	' How often a local time happens in a zone
	enum LocalKind as UInt8
		once
		' It is skipped, as when clocks go forward
		never
		twice
	endenum

	' What a zone does from first until just before last
	class ZoneInfo
		var first as std.time.SysSeconds
		var last as std.time.SysSeconds
		' How far ahead of UTC it is
		var offset as std.time.Seconds
		var is_daylight = false
		' Such as EDT
		var abbreviation = ""
	endclass

	' What a zone does around a local time.  When it happens once both are the
	' same, and otherwise they are what comes before and after the change
	class LocalInfo
		var kind = std.time_zone.LocalKind.once
		var before as std.time_zone.ZoneInfo
		var after as std.time_zone.ZoneInfo
	endclass

	' A place's rules for the time, such as America/New_York.  Without a name it
	' is UTC, which needs no database.  The database keeps a zone until the
	' program ends and never changes it, so copies and tasks can share one
	class TimeZone unsafe sendable
		private var zone as Handle

		function TimeZone( )
		endfunction

		unsafe function TimeZone( readonly other as std.time_zone.TimeZone )
			zone = other.zone
		endfunction

		' Throws an ErrorType when there is none
		unsafe function TimeZone( readonly name as String )
			__ZoneProblem( __ZoneFind( name, zone ), name )
		endfunction

		unsafe function __SetCurrent( )
			__ZoneProblem( __ZoneCurrent( zone ), "for this system" )
		endfunction

		unsafe function name( ) as String
			if is_null( zone ) then
				return "Etc/UTC"
			endif
			var units = Char8[64]
			var count = __ZoneName( zone, units, units.size( ) )
			if count > units.size( ) then
				units.resize( count )
				count = __ZoneName( zone, units, count )
			endif
			return __ZoneText( units, count )
		endfunction

		' What it does at a time
		unsafe function info( readonly time as std.time.SysSeconds ) as std.time_zone.ZoneInfo
			var result = std.time_zone.ZoneInfo( )
			var first = -Int64.Max
			var last = Int64.Max
			var offset = 0
			var daylight = 0
			if is_null( zone ) then
				result.abbreviation = "UTC"
			else
				var units = Char8[32]
				var count = __ZoneInfo( zone, time.time_since_epoch( ).count( ), first, last, offset, daylight, units, units.size( ) )
				if count < 0 or count > units.size( ) then
					throw ErrorType( "The time zone database has nothing for that time" )
				endif
				result.abbreviation = __ZoneText( units, count )
			endif
			result.first = std.time.SysSeconds( std.time.Seconds( first ) )
			result.last = std.time.SysSeconds( std.time.Seconds( last ) )
			result.offset = std.time.Seconds( offset )
			result.is_daylight = daylight <> 0
			return result
		endfunction

		' What it does around a local time
		function local_info( of D )( readonly time as std.time.BasicTimePoint( of std.time.LocalClock, D ) ) as std.time_zone.LocalInfo
			return std.time_zone.local_info( self, time )
		endfunction

		' The local time at a time
		function to_local( of D )( readonly time as std.time.BasicTimePoint( of std.time.SystemClock, D ) ) as std.time.BasicTimePoint( of std.time.LocalClock, std.refl.typeof( std.refl.value( D ) + std.refl.value( std.time.Seconds ) ) )
			return std.time_zone.to_local( self, time )
		endfunction

		' The time at a local time.  Without a Choose, one that happens twice or
		' never throws an ErrorType.  One that never does is the time of the change
		function to_sys( of D )( readonly time as std.time.BasicTimePoint( of std.time.LocalClock, D ) ) as std.time.BasicTimePoint( of std.time.SystemClock, std.refl.typeof( std.refl.value( D ) + std.refl.value( std.time.Seconds ) ) )
			return std.time_zone.to_sys( self, time )
		endfunction

		function to_sys( of D )( readonly time as std.time.BasicTimePoint( of std.time.LocalClock, D ), choose as std.time_zone.Choose ) as std.time.BasicTimePoint( of std.time.SystemClock, std.refl.typeof( std.refl.value( D ) + std.refl.value( std.time.Seconds ) ) )
			return std.time_zone.to_sys( self, time, choose )
		endfunction

		operator as String
			return name( )
		endoperator
	endclass

	' The zone of a name such as America/New_York.  Throws an ErrorType when there
	' is none
	function locate_zone( readonly name as String ) as std.time_zone.TimeZone
		return std.time_zone.TimeZone( name )
	endfunction

	' The zone that this computer is set to
	function current_zone( ) as std.time_zone.TimeZone
		var result = std.time_zone.TimeZone( )
		result.__SetCurrent( )
		return result
	endfunction

	' The names of all zones, in order
	unsafe function zone_names( ) as String[]
		var result as String[]
		var units = Char8[128]
		var count = __ZoneNameAt( 0, units, units.size( ) )
		while count >= 0
			if count > units.size( ) then
				units.resize( count )
				count = __ZoneNameAt( result.size( ), units, count )
			endif
			result.append( __ZoneText( units, count ) )
			count = __ZoneNameAt( result.size( ), units, units.size( ) )
		wend
		result.sort( )
		return result
	endfunction

	' Which release of the database this is, such as 2026c, or "" when that is not
	' known
	unsafe function database_version( ) as String
		var units = Char8[64]
		var count = __ZoneVersion( units, units.size( ) )
		if count < 0 or count > units.size( ) then
			return ""
		endif
		return __ZoneText( units, count )
	endfunction

	' What follows works with any class that has a name( ) as String and an
	' info( std.time.SysSeconds ) as std.time_zone.ZoneInfo

	function local_info( of Zone, D )( zone as Zone, time as std.time.BasicTimePoint( of std.time.LocalClock, D ) ) as std.time_zone.LocalInfo
		var result = std.time_zone.LocalInfo( )
		var since = time.time_since_epoch( ).floor( std.time.Seconds )
		' No zone is a day from UTC, so this is before or at the right one
		var info = zone.info( std.time.SysSeconds( since - std.time.Hours( 26 ) ) )
		var found = false
		var before = info
		while true
			var there = std.time.SysSeconds( since - info.offset )
			if there >= info.first and there < info.last then
				if found then
					result.kind = std.time_zone.LocalKind.twice
					result.after = info
					return result
				endif
				found = true
				result.before = info
				result.after = info
			elseif there < info.first and not found then
				' It was past the end of the one before, and is not yet in this one
				result.kind = std.time_zone.LocalKind.never
				result.before = before
				result.after = info
				return result
			elseif there < info.first then
				return result
			endif
			if info.last > std.time.SysSeconds( since + std.time.Hours( 26 ) ) then
				return result
			endif
			before = info
			info = zone.info( info.last )
		wend
	endfunction

	function to_local( of Zone, D )( zone as Zone, time as std.time.BasicTimePoint( of std.time.SystemClock, D ) ) as std.time.BasicTimePoint( of std.time.LocalClock, std.refl.typeof( std.refl.value( D ) + std.refl.value( std.time.Seconds ) ) )
		alias Result = std.refl.typeof( std.refl.value( D ) + std.refl.value( std.time.Seconds ) )
		return std.time.BasicTimePoint( of std.time.LocalClock, Result )( time.time_since_epoch( ) + zone.info( time.floor( std.time.Seconds ) ).offset )
	endfunction

	function to_sys( of Zone, D )( zone as Zone, time as std.time.BasicTimePoint( of std.time.LocalClock, D ) ) as std.time.BasicTimePoint( of std.time.SystemClock, std.refl.typeof( std.refl.value( D ) + std.refl.value( std.time.Seconds ) ) )
		alias Result = std.refl.typeof( std.refl.value( D ) + std.refl.value( std.time.Seconds ) )
		var info = std.time_zone.local_info( zone, time )
		switch info.kind
		case std.time_zone.LocalKind.never
			throw ErrorType( time as String + " never happens in " + zone.name( ) + ": clocks go from " + info.before.abbreviation + " to " + info.after.abbreviation )
		case std.time_zone.LocalKind.twice
			throw ErrorType( time as String + " happens twice in " + zone.name( ) + ": in " + info.before.abbreviation + " and in " + info.after.abbreviation )
		case std.time_zone.LocalKind.once
			return std.time.BasicTimePoint( of std.time.SystemClock, Result )( time.time_since_epoch( ) - info.before.offset )
		endswitch
	endfunction

	function to_sys( of Zone, D )( readonly zone as Zone, time as std.time.BasicTimePoint( of std.time.LocalClock, D ), choose as std.time_zone.Choose ) as std.time.BasicTimePoint( of std.time.SystemClock, std.refl.typeof( std.refl.value( D ) + std.refl.value( std.time.Seconds ) ) )
		alias Result = std.refl.typeof( std.refl.value( D ) + std.refl.value( std.time.Seconds ) )
		var info = std.time_zone.local_info( zone, time )
		if info.kind = std.time_zone.LocalKind.never then
			return std.time.BasicTimePoint( of std.time.SystemClock, Result )( info.after.first )
		endif
		if choose = std.time_zone.Choose.latest then
			return std.time.BasicTimePoint( of std.time.SystemClock, Result )( time.time_since_epoch( ) - info.after.offset )
		endif
		return std.time.BasicTimePoint( of std.time.SystemClock, Result )( time.time_since_epoch( ) - info.before.offset )
	endfunction

	' A time in a zone.  It is kept as the time that it is everywhere, so what
	' the zone's clocks do does not change it.  D is a unit of a second or less
	class BasicZonedTime( of D, Zone ) where __LosesNothing( Int64, std.One, D.Rep, D.Period )
		private var place as Zone
		private var time as std.time.BasicTimePoint( of std.time.SystemClock, D )

		function BasicZonedTime( )
		endfunction

		function BasicZonedTime( readonly zone as Zone )
			place = zone
		endfunction

		function BasicZonedTime( readonly zone as Zone, readonly time as std.time.BasicTimePoint( of std.time.SystemClock, D ) )
			place = zone
			self.time = time
		endfunction

		function zone( ) as Zone
			return place
		endfunction

		function sys_time( ) as std.time.BasicTimePoint( of std.time.SystemClock, D )
			return time
		endfunction

		function local_time( ) as std.time.BasicTimePoint( of std.time.LocalClock, D )
			return std.time_zone.to_local( place, time )
		endfunction

		' What the zone does at this time
		function info( ) as std.time_zone.ZoneInfo
			return place.info( time.floor( std.time.Seconds ) )
		endfunction

		' The same time in another zone
		function to_zone( of Other )( readonly zone as Other ) as std.time_zone.BasicZonedTime( of D, Other )
			return std.time_zone.BasicZonedTime( of D, Other )( zone, time )
		endfunction

		operator as std.time.BasicTimePoint( of std.time.SystemClock, D )
			return time
		endoperator

		operator as std.time.BasicTimePoint( of std.time.LocalClock, D )
			return local_time( )
		endoperator

		' Such as 2017-07-05 23:07:09 EDT
		operator as String
			var info = info( )
			return std.time.BasicTimePoint( of std.time.LocalClock, D )( time.time_since_epoch( ) + info.offset ) as String + " " + info.abbreviation
		endoperator

		' As a pattern of % and letters says, such as %F %T %z
		function format( readonly pattern as String ) as String
			var info = info( )
			var fields = __TimeFields( )
			std.time.BasicTimePoint( of std.time.LocalClock, D )( time.time_since_epoch( ) + info.offset ).__Fill( fields )
			fields.offset = info.offset.count( )
			fields.zone = info.abbreviation
			return __FormatTime( fields, __letters, pattern )
		endfunction

		const __letters = "aAbBcCdDeFgGhHIjmMprRSTuUVwWxXyYzZ"
	endclass

	alias ZonedTime = std.time_zone.BasicZonedTime( of std.time.Duration, std.time_zone.TimeZone )
	alias ZonedSeconds = std.time_zone.BasicZonedTime( of std.time.Seconds, std.time_zone.TimeZone )

	' A time, or a local time, in a zone.  A local time that happens twice or
	' never needs a Choose, or throws an ErrorType
	function zoned_time( of Zone, D )( readonly zone as Zone, readonly time as std.time.BasicTimePoint( of std.time.SystemClock, D ) ) as std.time_zone.BasicZonedTime( of std.refl.typeof( std.refl.value( D ) + std.refl.value( std.time.Seconds ) ), Zone )
		alias Result = std.refl.typeof( std.refl.value( D ) + std.refl.value( std.time.Seconds ) )
		return std.time_zone.BasicZonedTime( of Result, Zone )( zone, std.time.BasicTimePoint( of std.time.SystemClock, Result )( time ) )
	endfunction

	function zoned_time( of Zone, D )( readonly zone as Zone, readonly time as std.time.BasicTimePoint( of std.time.LocalClock, D ) ) as std.time_zone.BasicZonedTime( of std.refl.typeof( std.refl.value( D ) + std.refl.value( std.time.Seconds ) ), Zone )
		alias Result = std.refl.typeof( std.refl.value( D ) + std.refl.value( std.time.Seconds ) )
		return std.time_zone.BasicZonedTime( of Result, Zone )( zone, std.time_zone.to_sys( zone, time ) )
	endfunction

	function zoned_time( of Zone, D )( readonly zone as Zone, readonly time as std.time.BasicTimePoint( of std.time.LocalClock, D ), choose as std.time_zone.Choose ) as std.time_zone.BasicZonedTime( of std.refl.typeof( std.refl.value( D ) + std.refl.value( std.time.Seconds ) ), Zone )
		alias Result = std.refl.typeof( std.refl.value( D ) + std.refl.value( std.time.Seconds ) )
		return std.time_zone.BasicZonedTime( of Result, Zone )( zone, std.time_zone.to_sys( zone, time, choose ) )
	endfunction
endnamespace

operator =( readonly lhs as std.time_zone.TimeZone, readonly rhs as std.time_zone.TimeZone ) precedence 10 as Boolean
	return lhs.name( ) = rhs.name( )
endoperator

operator <>( readonly lhs as std.time_zone.TimeZone, readonly rhs as std.time_zone.TimeZone ) precedence 10 as Boolean
	return not ( lhs = rhs )
endoperator

' The same time in the same zone
operator =( of D, E, Zone )( lhs as std.time_zone.BasicZonedTime( of D, Zone ), rhs as std.time_zone.BasicZonedTime( of E, Zone ) ) precedence 10 as Boolean
	return lhs.sys_time( ) = rhs.sys_time( ) and lhs.zone( ) = rhs.zone( )
endoperator

operator <>( of D, E, Zone )( readonly lhs as std.time_zone.BasicZonedTime( of D, Zone ), readonly rhs as std.time_zone.BasicZonedTime( of E, Zone ) ) precedence 10 as Boolean
	return not ( lhs = rhs )
endoperator

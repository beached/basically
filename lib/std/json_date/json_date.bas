' PROVIDES: std.json.date, std.json.__count, std.json.__part
' PROVIDES: std.json.maps.Date, std.json.maps.Count, std.json.maps.Part
' Dates and times: points in time and most calendar types as strings, and
' durations and the years, months and days on their own as numbers.  It is
' beside std.json so that only the programs that want it compile std.time and
' std.calendar
import std.calendar
import std.json
import std.time

namespace std.json.maps
	' A std.calendar.YearMonthDay or std.time.SysDays is "2024-02-29", any other
	' time of the SystemClock "2024-02-29T13:14:15.123Z", and one of another
	' clock the same without the Z, with as many decimals as its unit has.  A
	' YearMonth is "2024-02", a MonthDay "02-29" and a Weekday "Thu".  Given a
	' pattern, such as "%d/%m/%Y", each is written and read as std.time does
	' with it
	class Date
		var pattern as String
		private var pattern_valid = false

		function Date( )
		endfunction

		function Date( pattern as String )
			self.pattern = pattern
			self.pattern_valid = pattern <> "" and std.__PatternProblem( pattern, "*", true ) = ""
		endfunction

		operator ()( pattern as String ) as std.json.maps.Date
			return std.json.maps.Date( pattern )
		endoperator

		' The dates and times this is for, so that on a member it reaches those in
		' an array, a map or a nullable value
		function takes( T as Type const ) as Boolean
			when T is std.calendar.YearMonthDay or T is std.calendar.YearMonth or T is std.calendar.MonthDay or T is std.calendar.Weekday then
				return true
			elsewhen std.refl.has_member( T, "time_since_epoch" ) then
				return std.refl.is_customized( std.json.Mapping( of T ) )
			else
				return false
			endwhen
		endfunction

		function kind( ) as std.json.Kind
			return std.json.Kind.string
		endfunction

		function write( of O, C )( out as O mutable, readonly value, values as C )
			alias T = std.refl.typeof( value )
			when T is std.time.SysDays then
				if pattern = "" then
					write( out, std.calendar.YearMonthDay( value ), values )
					return
				endif
			elsewhen T is std.calendar.YearMonthDay or T is std.calendar.YearMonth then
				var year = value.year( ).number( )
				if not value.ok( ) or year < 0 or year > 9999 then
					throw std.json.Error( "A date that does not exist, or is not in the years 0 to 9999, cannot be written" )
				endif
			elsewhen T is std.calendar.MonthDay or T is std.calendar.Weekday then
				if not value.ok( ) then
					throw std.json.Error( "A day that does not exist cannot be written" )
				endif
			endwhen
			if pattern <> "" then
				var text = value.format( pattern )
				out.write_string( text )
				return
			endif
			when T is std.calendar.YearMonthDay then
				var text = value as String
				out.write_string( text )
			elsewhen T is std.calendar.YearMonth then
				var text = value.format( "%Y-%m" )
				out.write_string( text )
			elsewhen T is std.calendar.MonthDay then
				var text = value.format( "%m-%d" )
				out.write_string( text )
			elsewhen T is std.calendar.Weekday then
				var text = value.format( "%a" )
				out.write_string( text )
			elsewhen T is std.time.SysDays then
				' Written above
			elsewhen T is std.time.BasicTimePoint( of std.time.SystemClock, T.Duration ) then
				var text = value.format( "%FT%TZ" )
				out.write_string( text )
			else
				var text = value.format( "%FT%T" )
				out.write_string( text )
			endwhen
		endfunction

		' All of the string has to be read.  With no pattern, a date has to be
		' just that, and a time of the SystemClock can be any form that
		' std.time.parse reads, where one with no offset is in UTC.  Decimals that
		' the unit of a time cannot hold are dropped
		function parse( of R, C )( T as Type const, reader as R mutable, values as C ) as T
			var start = reader.position( )
			var result as T
			var good = false
			when R is std.json.SimdReader then
				if reader.__read_plain_string_bytes( function( bytes )
					good = __parse_bytes( T, bytes, result )
				endfunction ) then
					if not good then
						reader.seek( start )
						throw reader.error( std.json.ParseReason.invalid_date, "Not a " + std.refl.typename( T ) + " as it is written here" )
					endif
					return result
				endif
			endwhen
			var text = reader.read_string( )
			var bytes = std.as_bytes( text )
			good = __parse_bytes( T, bytes, result )
			if not good then
				reader.seek( start )
				throw reader.error( std.json.ParseReason.invalid_date, "Not a " + std.refl.typename( T ) + " as it is written here" )
			endif
			return result
		endfunction

		function __parse_bytes( T as Type const, readonly bytes as View( of Byte[] ), result as T mutable ) as Boolean
			if pattern <> "" then
				if pattern_valid then
					var parsed = std.time.__parse_checked( bytes, pattern, result )
					return parsed.ok( ) and parsed.count( ) = bytes.size( )
				endif
				return __read_as( bytes, pattern, result )
			endif
			when T is std.calendar.YearMonth then
				return __read_as( bytes, "%Y-%m", result )
			elsewhen T is std.calendar.MonthDay then
				return __read_as( bytes, "%m-%d", result )
			elsewhen T is std.calendar.Weekday then
				return __read_as( bytes, "%a", result )
			elsewhen T is std.calendar.YearMonthDay or T is std.time.SysDays then
				' The length of 2024-02-29
				return std.time.parse( bytes, result ).ok( ) and bytes.size( ) = 10
			elsewhen T is std.time.BasicTimePoint( of std.time.SystemClock, T.Duration ) then
				return std.time.parse( bytes, result ).ok( )
			else
				' Only a time of the SystemClock has an offset
				return __read_as( bytes, "%FT%T", result )
			endwhen
		endfunction

		' Whether the whole of bytes is what pattern says
		private function __read_as( of V )( readonly bytes as View( of Byte[] ), readonly pattern as String, value as V mutable ) as Boolean
			var parsed = std.time.parse( bytes, pattern, value )
			return parsed.ok( ) and parsed.count( ) = bytes.size( )
		endfunction
	endclass

	' A duration as its count
	class Count
		function kind( ) as std.json.Kind
			return std.json.Kind.number
		endfunction

		function write( of O, C )( out as O mutable, readonly value, values as C )
			out.write_number( value.count( ) )
		endfunction

		function parse( of R, C )( T as Type const, reader as R mutable, values as C ) as T
			alias Units = T.Rep
			return T( reader.read_number( Units ) )
		endfunction
	endclass

	' A std.calendar.Year, Month or Day as its number
	class Part
		function kind( ) as std.json.Kind
			return std.json.Kind.number
		endfunction

		function write( of O, C )( out as O mutable, readonly value, values as C )
			if not value.ok( ) then
				throw std.json.Error( "A year, month or day that does not exist cannot be written" )
			endif
			out.write_number( value.number( ) )
		endfunction

		function parse( of R, C )( T as Type const, reader as R mutable, values as C ) as T
			var start = reader.position( )
			var result = T( reader.read_number( Int64 ) )
			if not result.ok( ) then
				reader.seek( start )
				throw reader.error( std.json.ParseReason.number_out_of_range, "Not a " + std.refl.typename( T ) )
			endif
			return result
		endfunction
	endclass
endnamespace

namespace std.json
	' Dates and times as strings
	const date = std.json.maps.Date( )
	const __count = std.json.maps.Count( )
	const __part = std.json.maps.Part( )
endnamespace

@std.json.date
customize std.json.Mapping( of std.calendar.YearMonthDay )
	alias Values = std.json.__NoValues
endcustomize

@std.json.date
customize std.json.Mapping( of std.calendar.YearMonth )
	alias Values = std.json.__NoValues
endcustomize

@std.json.date
customize std.json.Mapping( of std.calendar.MonthDay )
	alias Values = std.json.__NoValues
endcustomize

@std.json.date
customize std.json.Mapping( of std.calendar.Weekday )
	alias Values = std.json.__NoValues
endcustomize

@std.json.date
customize( of D ) std.json.Mapping( of std.time.BasicTimePoint( of std.time.SystemClock, D ) )
	alias Values = std.json.__NoValues
endcustomize

@std.json.date
customize( of D ) std.json.Mapping( of std.time.BasicTimePoint( of std.time.LocalClock, D ) )
	alias Values = std.json.__NoValues
endcustomize

@std.json.date
customize( of D ) std.json.Mapping( of std.time.BasicTimePoint( of std.time.UtcClock, D ) )
	alias Values = std.json.__NoValues
endcustomize

@std.json.date
customize( of D ) std.json.Mapping( of std.time.BasicTimePoint( of std.time.TaiClock, D ) )
	alias Values = std.json.__NoValues
endcustomize

@std.json.date
customize( of D ) std.json.Mapping( of std.time.BasicTimePoint( of std.time.GpsClock, D ) )
	alias Values = std.json.__NoValues
endcustomize

@std.json.__count
customize( of R, P ) std.json.Mapping( of std.time.BasicDuration( of R, P ) )
	alias Values = std.json.__NoValues
endcustomize

@std.json.__part
customize std.json.Mapping( of std.calendar.Year )
	alias Values = std.json.__NoValues
endcustomize

@std.json.__part
customize std.json.Mapping( of std.calendar.Month )
	alias Values = std.json.__NoValues
endcustomize

@std.json.__part
customize std.json.Mapping( of std.calendar.Day )
	alias Values = std.json.__NoValues
endcustomize

' PROVIDES: std.json.zoned_time, std.json.maps.ZonedTime
' A time in a zone as RFC 9557 text, with the offset that the zone has then and
' its name, such as "2024-02-29T13:14:15+01:00[Europe/Paris]".  Reading is for a
' std.time_zone.TimeZone, which is found by that name
import std.json
import std.time
import std.time_zone

namespace std.json.maps
	class ZonedTime
		function kind( ) as std.json.Kind
			return std.json.Kind.string
		endfunction

		unsafe function write( of O, C )( out as O mutable, readonly value, values as C )
			var text = ""
			try
				text = std.time_zone.format_rfc9557( value )
			catch( e as std.ErrorType )
				_ = e
				throw std.json.Error( "A time outside the years 0 to 9999 cannot be written" )
			endtry
			out.write_string( text )
		endfunction

		unsafe function parse( of R, C )( T as Type const, reader as R mutable, values as C ) as T
			alias Zone = std.refl.typeof( std.refl.value( T ).zone( ) )
			when Zone is std.time_zone.TimeZone then
				var start = reader.position( )
				var result as T
				var parsed = reader.read_text( function( bytes )
					return std.time_zone.parse_rfc9557( bytes, result )
				endfunction )
				if not parsed.ok( ) then
					reader.seek( start )
					throw reader.error( std.json.ParseReason.invalid_date, "Expected an RFC 9557 time of a known zone, with the offset that the zone has then" )
				endif
				return result
			else
				const unknown_zone = std.json.__refuse( "std.json cannot read a " + std.refl.typename( T ) + ", as only a std.time_zone.TimeZone is found by its name" )
			endwhen
		endfunction
	endclass
endnamespace

namespace std.json
	const zoned_time = std.json.maps.ZonedTime( )
endnamespace

@std.json.zoned_time
customize( of D, Zone ) std.json.Mapping( of std.time_zone.BasicZonedTime( of D, Zone ) )
	alias Values = std.json.__NoValues
endcustomize

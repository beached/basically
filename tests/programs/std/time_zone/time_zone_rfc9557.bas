' EXPECT: exit 0
' OUTPUT: 2024-02-29T13:14:15+01:00[Europe/Paris]
' OUTPUT: 2024-02-29T13:14:15+01:00[Europe/Paris] 60 Europe/Paris
' OUTPUT: 1890-10-11T19:42:20+00:09[Europe/Paris] true
' OUTPUT: 1970-01-01T00:00:00+00:00[Etc/UTC]
' OUTPUT: 2024-07-01T14:00:00+02:00[Europe/Paris]
' OUTPUT: 2024-07-01T14:00:00+02:00[Europe/Paris]
' OUTPUT: 2024-02-29T13:14:15+01:00[Europe/Paris]
' OUTPUT: 2024-02-29T13:14:15+01:00[Europe/Paris]
' OUTPUT: 2024-02-29T13:14:15.250000000+01:00[Europe/Paris]
' OUTPUT: refused 14
' RFC 9557 text of a time in a zone, written and read
import std.time
import std.time_zone

function read( readonly text as String )
	var time as std.time_zone.ZonedSeconds
	var parsed = std.time_zone.parse_rfc9557( text, time )
	if parsed.ok( ) then
		std.io.println( std.time_zone.format_rfc9557( time ) )
	else
		std.io.println( "not read: {}", text )
	endif
endfunction

function accepts( readonly text as String ) as Boolean
	var time as std.time_zone.ZonedSeconds
	var parsed = std.time_zone.parse_rfc9557( text, time )
	return parsed.ok( )
endfunction

function Main( ) as Int32
	var paris = std.time_zone.locate_zone( "Europe/Paris" )
	var now = std.time_zone.zoned_time( paris, std.time.SysSeconds( std.time.Seconds( 1709208855 ) ) )
	var text = std.time_zone.format_rfc9557( now )
	std.io.println( text )

	var back as std.time_zone.ZonedSeconds
	var parsed = std.time_zone.parse_rfc9557( text, back )
	std.io.println( "{} {} {}", std.time_zone.format_rfc9557( back ), parsed.offset( ).count( ), parsed.zone( ) )

	' An offset that had seconds, which the time does not lose
	var old = std.time_zone.zoned_time( paris, std.time.SysSeconds( std.time.Seconds( -2500000000 ) ) )
	var old_text = std.time_zone.format_rfc9557( old )
	var old_back as std.time_zone.ZonedSeconds
	var old_parsed = std.time_zone.parse_rfc9557( old_text, old_back )
	_ = old_parsed
	std.io.println( "{} {}", old_text, old_back.sys_time( ) = old.sys_time( ) )

	var utc as std.time_zone.ZonedSeconds
	std.io.println( std.time_zone.format_rfc9557( utc ) )

	' Z and -00:00 leave the offset to the zone
	read( "2024-07-01T12:00:00Z[Europe/Paris]" )
	read( "2024-07-01T12:00:00-00:00[!Europe/Paris]" )
	' Tags that are not understood are passed over
	read( "2024-02-29T13:14:15+01:00[Europe/Paris][knort=blargel][u-ca=hebrew]" )
	read( "2024-02-29T13:14:15+01:00[!Europe/Paris][!u-ca=iso8601]" )
	var fine as std.time_zone.ZonedTime
	var fine_parsed = std.time_zone.parse_rfc9557( "2024-02-29T13:14:15.25+01:00[Europe/Paris]", fine )
	_ = fine_parsed
	std.io.println( std.time_zone.format_rfc9557( fine ) )

	var bad = { "2024-02-29T13:14:15+02:00[Europe/Paris]",
	            "2024-02-29T13:14:15+01:00",
	            "2024-02-29T13:14:15[Europe/Paris]",
	            "2024-02-29T13:14+01:00[Europe/Paris]",
	            "2024-02-29T13:14:15+01:00[+01:00]",
	            "2024-02-29T13:14:15+01:00[Europe/Nowhere]",
	            "2024-02-29T13:14:15+01:00[../Europe/Paris]",
	            "2024-02-29T13:14:15+01:00[Europe/Paris][!knort=blargel]",
	            "2024-02-29T13:14:15+01:00[Europe/Paris][_foo=bar]",
	            "2024-02-29T13:14:15+01:00[Europe/Paris][!u-ca=hebrew]",
	            "2024-02-29T13:14:15+01:00[Europe/Paris][u-ca=hebrew][!u-ca=iso8601]",
	            "2024-02-29T13:14:15+01:00[u-ca=iso8601][Europe/Paris]",
	            "2024-02-29T13:14:15+01:00[Europe/Paris",
	            "2024-02-30T13:14:15+01:00[Europe/Paris]" }
	var refused = 0
	foreach one in bad
		if accepts( one ) then
			std.io.println( "accepted {}", one )
		else
			refused += 1
		endif
	next
	std.io.println( "refused {}", refused )
	return 0
endfunction

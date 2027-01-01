' EXPECT: exit 0
' OUTPUT: {"when":"2024-02-29T13:14:15+01:00[Europe/Paris]","list":["2024-07-01T14:00:00+02:00[Europe/Paris]"]}
' OUTPUT: true
' OUTPUT: 8 invalid_date
' OUTPUT: not written
' A time in a zone is RFC 9557 text
import std.json
import std.json_time_zone
import std.time
import std.time_zone

class Holder
	var when as std.time_zone.ZonedSeconds
	var list as std.time_zone.ZonedSeconds[]
endclass

function Main( ) as Int32
	var text = "{\"when\":\"2024-02-29T13:14:15+01:00[Europe/Paris]\",\"list\":[\"2024-07-01T12:00:00Z[Europe/Paris]\"]}"
	var holder = std.json.from_json( Holder, text )
	var written = std.json.to_json( holder )
	std.io.println( written )
	std.io.println( "{}", std.json.to_json( std.json.from_json( Holder, written ) ) = written )
	try
		_ = std.json.from_json( Holder, "{\"when\":\"2024-02-29T13:14:15+01:00\",\"list\":[]}" )
		std.io.println( "read" )
	catch( e as std.json.ParseError )
		std.io.println( "{} {}", e.offset, e.reason )
	endtry

	' Year 10000 has no RFC 9557 text
	var far as std.time_zone.ZonedSeconds
	far = std.time_zone.zoned_time( std.time_zone.locate_zone( "Europe/Paris" ), std.time.SysSeconds( std.time.Seconds( 253402300800 ) ) )
	try
		std.io.println( std.json.to_json( far ) )
	catch( e as std.json.Error )
		_ = e
		std.io.println( "not written" )
	endtry
	return 0
endfunction

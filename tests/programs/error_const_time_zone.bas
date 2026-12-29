' EXPECT: error it uses a time zone
' A constant cannot be of the zones of the machine that compiles it
import std.time
import std.time_zone

unsafe function Offset( ) as Int64
	var zone = std.time_zone.locate_zone( "America/New_York" )
	return zone.info( std.time.SysSeconds( std.time.Seconds( 0 ) ) ).offset.count( )
endfunction

unsafe function Main( ) as Int32
	const offset = Offset( )
	std.io.println( offset )
	return 0
endfunction

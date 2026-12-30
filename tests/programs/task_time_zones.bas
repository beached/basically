' EXPECT: exit 0
' OUTPUT: true true true
' OUTPUT: America/New_York Europe/London Asia/Tokyo
' Tasks load the same zones at the same time, and each gets the same answers
import std.task
import std.time
import std.time_zone

unsafe function Offsets( ) as Int64
	var total = 0
	var names = { "America/New_York", "Europe/London", "Asia/Tokyo", "Australia/Lord_Howe", "Asia/Kolkata" }
	foreach name in names
		var zone = std.time_zone.locate_zone( name )
		total = total + zone.info( std.time.SysSeconds( std.time.Seconds( 1720000000 ) ) ).offset.count( )
	next
	total = total + std.time_zone.zone_names( ).size( )
	total = total + std.time.leap_seconds( ).size( )
	return total
endfunction

unsafe function Main( ) as Int32
	var first = std.task.run( function( ) Offsets( ) )
	var second = std.task.run( function( ) Offsets( ) )
	var third = std.task.run( function( ) Offsets( ) )
	var here = Offsets( )
	std.io.dumpln( " ", std.task.wait( first ) = here, std.task.wait( second ) = here, std.task.wait( third ) = here )
	std.io.dumpln( " ", std.time_zone.locate_zone( "America/New_York" ).name( ), std.time_zone.locate_zone( "Europe/London" ).name( ), std.time_zone.locate_zone( "Asia/Tokyo" ).name( ) )
	return 0
endfunction

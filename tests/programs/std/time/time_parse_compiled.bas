' EXPECT: exit 0
' OUTPUT: done
' std.time.parse makes code of its own for a pattern that is known while
' compiling.  It has to read as a pattern that is only known when the program
' runs is read
import std.calendar
import std.time

class Kept
	var pattern as String
endclass

' pattern is constant in Check, and is not once it is in an object that varies
function Check( text as String, pattern as String const, ok as Boolean )
	var kept = Kept( pattern )
	var first as std.time.SysSeconds
	var second as std.time.SysSeconds
	var compiled = std.time.parse( text, pattern, first )
	var read = std.time.parse( text, kept.pattern, second )
	if compiled.ok( ) <> ok or read.ok( ) <> ok or first <> second or compiled.count( ) <> read.count( ) or compiled.offset( ) <> read.offset( ) then
		std.io.println( "failed: \"{}\" with {}: {} {} and {} {}", text, pattern, compiled.ok( ), first, read.ok( ), second )
	endif
endfunction

function Main( _ as String[] ) as Int32
	Check( "Sun Aug 31 00:29:15 +0000 2014", "%a %b %d %H:%M:%S %z %Y", true )
	Check( "SUNDAY  august 31 00:29:15 -0730 2014 and more", "%a %b %d %H:%M:%S %z %Y", true )
	Check( "Mon Aug 31 00:29:15 +0000 2014", "%a %b %d %H:%M:%S %z %Y", false )
	Check( "Xyz Aug 31 00:29:15 +0000 2014", "%a %b %d %H:%M:%S %z %Y", false )
	Check( "Su", "%a", false )
	Check( "2023-02-29", "%Y-%m-%d", false )
	Check( "2024-02-29", "%Y-%m-%d", true )
	Check( "2024-04-31", "%F", false )
	Check( "2000-02-29T23:59:59", "%FT%T", true )
	Check( "31.12.99 11:05 pm", "%d.%m.%y %I:%M %p", true )
	Check( "100% 2024 060", "100%% %Y %j", true )
	Check( "2024 2 29 +01:30", "%Y %m %d %Ez", true )
	Check( "19700101", "%4Y%2m%2d", true )
	Check( "2024-W09-4", "%G-W%V-%u", true )
	Check( "2024-02-29 junk", "%Y/%m/%d", false )
	std.io.println( "done" )
	return 0
endfunction

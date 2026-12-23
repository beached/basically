' EXPECT: trap
' A pattern that is only known when the program runs is checked then
import std.calendar

function Main( args as String[] ) as Int32
	var format = "{:%H}"
	std.io.println( format, std.calendar.May )
	return 0
endfunction

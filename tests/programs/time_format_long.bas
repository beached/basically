' EXPECT: exit 0
' OUTPUT: done
' The text of a pattern is gathered 64 bytes at a time.  What is longer than
' that, in one piece or many, has to come out whole
import std.calendar
import std.time

function Check( readonly shown as String, readonly wanted as String )
	if shown <> wanted then
		std.io.println( "failed: \"{}\" is not \"{}\"", shown, wanted )
	endif
endfunction

function Main( _ as String[] ) as Int32
	var time as std.time.SysSeconds
	_ = std.time.parse( "2024-02-29 13:05:09", "%F %T", time )

	' Many short pieces across the end of what is gathered
	var pattern = ""
	var wanted = ""
	for n = 0 to 40
		pattern.append( "%Y é " )
		wanted.append( "2024 é " )
		Check( time.format( pattern ), wanted )
	next

	' One run of text that is longer than all of it, after some that is not
	var run = ""
	for n = 0 to 100
		run.append( "x" )
	next
	var long_pattern = "%d" + run + "%m"
	var long_wanted = "29" + run + "02"
	Check( time.format( long_pattern ), long_wanted )

	Check( time.format( "%a %b %d %H:%M:%S %z %Y" ), "Thu Feb 29 13:05:09 +0000 2024" )
	Check( time.format( "" ), "" )
	std.io.println( "done" )
	return 0
endfunction

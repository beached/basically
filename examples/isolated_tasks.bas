' Parses input that cannot be trusted, each piece in a program of its own, so
' that a bug in the parser cannot take this one down.  Two of the inputs find
' bugs that a thread would not survive: one crashes, and one never ends
'
'   basically -o isolated_tasks examples/isolated_tasks.bas && ./isolated_tasks
import std.process
import std.task
import std.time

' A line such as "apples:12"
class Record
	var name = ""
	var count = 0
endclass

class ParseError
	var why = ""

	function ParseError( readonly why as String )
		self.why = why
	endfunction
endclass

' An error goes back to the program that waits as its own type, so it has to say
' how it is sent, as it declares a constructor
customize std.Binary( of ParseError )
	function write( out as std.binary.Writer mutable, readonly value as ParseError )
		out.write( value.why )
	endfunction

	function read( from as std.binary.Reader mutable ) as ParseError
		return ParseError( from.read( String ) )
	endfunction
endcustomize

function Parse( readonly line as String ) as Record
	var units = line.code_units( )
	var at = 0
	' Skips the blanks in front.  The bugs: an empty line has no units[0], and
	' a tab is never passed
	while units[at] = 32 as Char8 or units[at] = 9 as Char8
		if units[at] = 32 as Char8 then
			at += 1
		endif
	wend

	var name as Char8[]
	while at < units.size( ) and units[at] <> 58 as Char8
		name.append( units[at] )
		at += 1
	wend
	if at = units.size( ) then
		throw ParseError( "there is no ':'" )
	endif
	at += 1

	var record as Record
	record.name = String( name )
	var number = std.numeric.from_chars( units, record.count, at )
	if number.count = 0 or at + number.count <> units.size( ) then
		throw ParseError( "the count is not a number" )
	endif
	return record
endfunction

unsafe function Main( ) as Int32
	readonly var lines = { "apples:12", " pears:7", "plums:many", "figs", "", "\tdates:3", "limes:40" } as String[]
	foreach line in lines
		var parsing = std.process.isolate( Parse, line )
		try
			var record = std.task.wait( std.task.timeout( parsing, std.time.seconds( 1 ) ) )
			std.io.println( $"{line}: {record.count} {record.name}" )
		catch( error as ParseError )
			std.io.println( $"{line}: not a record, {error.why}" )
		catch( error as std.process.IsolatedError )
			std.io.println( $"{line}: {error.text}" )
		catch( _ as std.task.TimeoutError )
			std.io.println( $"{line}: took too long" )
		endtry
	next
	return 0
endfunction

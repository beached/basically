' EXPECT: exit 0
' OUTPUT: 150
' OUTPUT: naïveé bé é 日本é 5 1 0 2 4
' OUTPUT: 0123 9900 198
' OUTPUT: bad TRUE
' OUTPUT: cancelled
' OUTPUT: 19019
' ParallelMap: order, moves, errors, tokens and nesting
class Res
	private var h as Handle
	var id = 0
	unsafe function Res( n as Int64 )
		id = n
	endfunction
endclass
class Bad
	var n = 0
	function Bad( n as Int64 )
		self.n = n
	endfunction
endclass
function Same( a as Int64[], b as Int64[] ) as Boolean
	if a.Size( ) <> b.Size( ) then
		return false
	endif
	for i = 0 to a.Size( )
		if a[i] <> b[i] then
			return false
		endif
	next
	return true
endfunction
function Square( n as Int64 ) as Int64
	return n * n
endfunction
function Numbers( count as Int64 ) as Int64[]
	var result as Int64[]
	for i = 0 to count
		result.Append( i )
	next
	return result
endfunction
function Main( args as String[] ) as Int32
	' In order, whatever the size
	var right = 0
	for size = 0 to 150
		var expected as Int64[]
		for i = 0 to size
			expected.Append( i * i )
		next
		if Same( std.task.ParallelMap( Numbers( size ), Square ), expected ) then
			right = right + 1
		endif
	next
	std.io.PrintLn( right as String )
	' Text to other types, and captured variables
	var words = { "naïve", "b", "", "日本" }
	var suffix = "é"
	foreach s in std.task.ParallelMap( words, function( w ) w + suffix )
		std.io.Print( s + " " )
	next
	foreach n in std.task.ParallelMap( words, function( w ) w.Size( ) )
		std.io.Print( n as String + " " )
	next
	std.io.PrintLn( words.Size( ) as String )
	' Rows, and what can only be moved, in and out
	foreach row in std.task.ParallelMap( Numbers( 4 ), function( n ) Numbers( n ) )
		std.io.Print( row.Size( ) as String )
	next
	var rs as Res[]
	for i = 0 to 100
		rs.Append( Res( i ) )
	next
	var total = 0
	var last = 0
	foreach r in std.task.ParallelMap( rs, function( r ) Res( r.id * 2 ) )
		total = total + r.id
		last = r.id
	next
	std.io.PrintLn( " " + total as String + " " + last as String )
	' The first error cancels the rest, which would sleep for a minute
	try
		std.task.ParallelMap( Numbers( 100 ), function( n, token )
			if n >= 70 then
				throw Bad( n )
			endif
			token.Sleep( std.time.Seconds( 60 ) )
			return n
		endfunction )
		std.io.PrintLn( "not reached" )
	catch( e as Bad )
		std.io.PrintLn( "bad " + ( e.n >= 70 ) as String )
	endtry
	' A token cancels it
	var limit as std.task.Token
	try
		std.task.ParallelMap( Numbers( 10 ), function( n, token )
			token.Sleep( std.time.Seconds( 60 ) )
		endfunction, limit.Child( std.time.Milliseconds( 5 ) ) )
	catch( e as std.task.CancelledError )
		std.io.PrintLn( "cancelled" )
	endtry
	' Inside others
	var nested = std.task.ParallelMap( Numbers( 40 ), function( n )
		var sum = 0
		foreach x in std.task.ParallelMap( Numbers( n ), Square )
			sum = sum + x
		next
		return sum
	endfunction )
	std.io.PrintLn( nested[39] as String )
	return 0
endfunction

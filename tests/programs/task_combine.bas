' EXPECT: exit 0
' OUTPUT: twice 40
' OUTPUT: 2
' OUTPUT: got 5
' OUTPUT: missing lost
' OUTPUT: kept 7
' OUTPUT: 124750
' OUTPUT: no lost
' OUTPUT: error 13
' OUTPUT: any
' OUTPUT: éok
' OUTPUT: -1
' OUTPUT: cancelled
' OUTPUT: timeout
' OUTPUT: 0 1 2 3 4 5 6 7 8 9 10 11 12 13 14 15 16 17 18 19 20 21 22 23 24 25 26 27 28 29 
' OUTPUT: all: missing a name
' OUTPUT: 0
' OUTPUT: won 99
' OUTPUT: 10
' OUTPUT: counted 6
' OUTPUT: TRUE
' AndThen, Recover, All and Race
class Res
	private var h as Handle
	var id = 0
	unsafe function Res( n as Int64 )
		id = n
	endfunction
endclass
class Missing
	var name = ""
	function Missing( name as String )
		self.name = name
	endfunction
endclass
' Its copies share a count in the C library, whose functions several threads can
' use at once
class Counted unsafe sendable
	private var h as Handle
	var n = 0
	unsafe function Counted( n as Int64 )
		self.n = n
	endfunction
	unsafe function Counted( other as Counted )
		n = other.n
	endfunction
endclass
function Forever( token as std.task.Token ) as Int64
	while true
		token.Check( )
	wend
endfunction
function Find( name as String ) as String
	if name.Size( ) > 3 then
		throw Missing( name )
	endif
	if name = "bad" then
		throw 13
	endif
	return "é" + name
endfunction
function Outcome( of T )( task as Task( of T ) ) as String
	var mine = task
	var result = ""
	try
		result = std.task.Wait( mine ) as String
	catch( e as Missing )
		result = "missing " + e.name
	catch( e as std.task.CancelledError )
		result = "cancelled"
	catch( e as std.task.TimeoutError )
		result = "timeout"
	catch( e as Int64 )
		result = "error " + e as String
	endtry
	return result
endfunction
function After( n as Int64, ms as Int64 ) as Task( of Int64 )
	return std.task.Run( function( token )
		token.Sleep( std.time.Milliseconds( ms ) )
		return n
	endfunction )
endfunction
function Fails( name as String ) as Task( of String )
	return std.task.Run( function( ) Find( name ) )
endfunction
function Main( args as String[] ) as Int32
	' AndThen: another type, a token, no result, errors that skip it
	std.io.PrintLn( Outcome( std.task.AndThen( After( 20, 1 ), function( n ) "twice " + ( n * 2 ) as String ) ) )
	std.io.PrintLn( Outcome( std.task.AndThen( After( 1, 0 ), function( n, token )
		token.Check( )
		return n + 1
	endfunction ) ) )
	std.task.Wait( std.task.AndThen( After( 5, 0 ), function( n )
		std.io.PrintLn( "got " + n as String )
	endfunction ) )
	std.io.PrintLn( Outcome( std.task.AndThen( Fails( "lost" ), function( s ) s + " never" ) ) )
	' It moves what cannot be copied from one to the next
	var made = std.task.Run( function( ) Res( 6 ) )
	var kept = std.task.Wait( std.task.AndThen( made, function( r )
		r.id
		return Res( r.id + 1 )
	endfunction ) )
	std.io.PrintLn( "kept " + kept.id as String )
	' A long chain, each in its turn
	var chain = After( 0, 0 )
	for i = 0 to 500
		chain = std.task.AndThen( chain, function( n ) n + i )
	next
	std.io.PrintLn( Outcome( chain ) )
	' Recover: one type of error, any error, and one that is not recovered from
	std.io.PrintLn( Outcome( std.task.Recover( Fails( "lost" ), Missing, function( e ) "no " + e.name ) ) )
	std.io.PrintLn( Outcome( std.task.Recover( Fails( "bad" ), Missing, function( e ) "no " + e.name ) ) )
	std.io.PrintLn( Outcome( std.task.Recover( Fails( "bad" ), function( ) "any" ) ) )
	std.io.PrintLn( Outcome( std.task.Recover( Fails( "ok" ), function( ) "any" ) ) )
	std.io.PrintLn( Outcome( std.task.Recover( std.task.Timeout( std.task.Run( Forever ), std.time.Milliseconds( 5 ) ), std.task.TimeoutError, function( e ) -1 ) ) )
	' Cancelling the last of a chain cancels what it waits for, and is not
	' recovered from
	var last = std.task.Recover( std.task.AndThen( std.task.Run( Forever ), function( n ) n ), function( ) 0 )
	std.task.Cancel( last )
	std.io.PrintLn( Outcome( last ) )
	std.io.PrintLn( Outcome( std.task.Timeout( std.task.AndThen( std.task.Run( Forever ), function( n ) n ), std.time.Milliseconds( 5 ) ) ) )
	' All: in order, or the first error, which cancels the rest
	var tasks as Task( of Int64 )[]
	for i = 0 to 30
		tasks.Append( After( i, ( 30 - i ) % 4 ) )
	next
	foreach n in std.task.Wait( std.task.All( tasks ) )
		std.io.Print( n as String + " " )
	next
	std.io.PrintLn( "" )
	var some as Task( of Int64 )[]
	for i = 0 to 20
		some.Append( After( i, 60000 ) )
	next
	some.Append( std.task.Run( function( ) Find( "a name" ).Size( ) ) )
	var all = std.task.All( some )
	try
		std.io.PrintLn( std.task.Wait( all ).Size( ) as String )
	catch( e as Missing )
		std.io.PrintLn( "all: missing " + e.name )
	endtry
	var none as Task( of Int64 )[]
	std.io.PrintLn( std.task.Wait( std.task.All( none ) ).Size( ) as String )
	' Race
	var racers as Task( of Int64 )[]
	for i = 0 to 20
		racers.Append( After( i, 60000 ) )
	next
	racers.Append( After( 99, 2 ) )
	std.io.PrintLn( "won " + Outcome( std.task.Race( racers ) ) )
	' Together
	var parts as Task( of Int64 )[]
	for i = 1 to 5
		parts.Append( After( i, 1 ) )
	next
	std.io.PrintLn( Outcome( std.task.Timeout( std.task.AndThen( std.task.All( parts ), function( ns )
		var total = 0
		foreach n in ns
			total = total + n
		next
		return total
	endfunction ), std.time.Seconds( 60 ) ) ) )
	' Dropped and detached
	for i = 0 to 20
		var dropped = std.task.AndThen( std.task.Run( Forever ), function( n ) n )
		std.task.Detach( std.task.AndThen( After( i, 1 ), function( n ) n ) )
	next
	var c = Counted( 3 )
	var shared = std.task.Run( function( ) c.n )
	std.io.PrintLn( "counted " + ( c.n + std.task.Wait( shared ) ) as String )
	std.io.PrintLn( std.refl.sendable( Counted ) as String )
	return 0
endfunction

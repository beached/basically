' EXPECT: exit 0
' OUTPUT: done FALSE
' OUTPUT: The task was cancelled
' OUTPUT: free 1
' OUTPUT: dropped
' OUTPUT: The task took too long
' OUTPUT: The task took too long
' OUTPUT: result 7
' OUTPUT: The task was cancelled
' OUTPUT: The task was cancelled
' OUTPUT: all FALSETRUE
' OUTPUT: cancelled 20
' OUTPUT: 780
' Tokens: tasks that are cancelled, dropped or too late
class Res
	private var h as Handle
	var id = 0
	unsafe function Res( n as Int64 )
		id = n
	endfunction
	function ~Res( )
		if id > 0 then
			std.io.PrintLn( "free " + id as String )
		endif
	endfunction
endclass
' Works until it is cancelled
function Forever( token as std.task.Token ) as Int64
	var n = 0
	while true
		token.Check( )
		n = n + 1
	wend
endfunction
function Outcome( of T )( task as Task( of T ) ) as String
	var mine = task
	var result = ""
	try
		result = "result " + std.task.Wait( mine ) as String
	catch( e as std.task.CancelledError )
		result = e.Message( )
	catch( e as std.task.TimeoutError )
		result = e.Message( )
	endtry
	return result
endfunction
function Main( args as String[] ) as Int32
	' Cancelled by hand
	var a = std.task.Run( Forever )
	std.io.PrintLn( "done " + std.task.WaitFor( a, std.time.Milliseconds( 5 ) ) as String )
	std.task.Cancel( a )
	std.io.PrintLn( Outcome( a ) )
	' Dropped, which cancels it
	if true then
		var r = Res( 1 )
		var dropped = std.task.Run( function( token )
			token.Sleep( std.time.Seconds( 60 ) )
			std.io.PrintLn( "not reached " + r.id as String )
		endfunction )
		std.time.Sleep( std.time.Milliseconds( 20 ) )
	endif
	std.io.PrintLn( "dropped" )
	' Too late, whether the work looks at its token or not
	std.io.PrintLn( Outcome( std.task.Timeout( std.task.Run( Forever ), std.time.Milliseconds( 5 ) ) ) )
	std.io.PrintLn( Outcome( std.task.Timeout( std.task.Run( function( )
		std.time.Sleep( std.time.Milliseconds( 200 ) )
		return 1
	endfunction ), std.time.Milliseconds( 5 ) ) ) )
	' In time
	std.io.PrintLn( Outcome( std.task.Timeout( std.task.Run( function( ) 7 ), std.time.Seconds( 60 ) ) ) )
	' A child's token is cancelled with its parent's
	var parent = std.task.Run( function( token )
		var child = std.task.Run( Forever, token )
		return std.task.Wait( child )
	endfunction )
	std.task.Cancel( parent )
	std.io.PrintLn( Outcome( parent ) )
	' A token of one's own, for several tasks
	var all as std.task.Token
	var tasks as Task( of Int64 )[]
	for i = 0 to 20
		tasks.Append( std.task.Run( Forever, all ) )
	next
	var limited = all.Child( std.time.Milliseconds( 5 ) )
	std.io.PrintLn( Outcome( std.task.Run( Forever, limited ) ) )
	std.io.PrintLn( "all " + all.IsCancelled( ) as String + limited.IsCancelled( ) as String )
	all.Cancel( )
	var cancelled = 0
	while tasks.Size( ) > 0
		if Outcome( tasks.Pop( ) ) = "The task was cancelled" then
			cancelled = cancelled + 1
		endif
	wend
	std.io.PrintLn( "cancelled " + cancelled as String )
	' More timed waits than there are threads, each for a task that needs one
	var outer as Task( of Int64 )[]
	for i = 0 to 40
		outer.Append( std.task.Run( function( )
			var inner = std.task.Run( function( ) i )
			return std.task.Wait( std.task.Timeout( inner, std.time.Seconds( 60 ) ) )
		endfunction ) )
	next
	var total = 0
	while outer.Size( ) > 0
		total = total + std.task.Wait( outer.Pop( ) )
	wend
	std.io.PrintLn( total as String )
	return 0
endfunction

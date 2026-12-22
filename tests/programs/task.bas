' EXPECT: exit 0
' OUTPUT: 46368
' OUTPUT: héllo from a function
' OUTPUT: 21900
' OUTPUT: half 4
' OUTPUT: caught é is not even 7
' OUTPUT: free 2
' OUTPUT: back 12
' OUTPUT: no result
' OUTPUT: end
' OUTPUT: free 12
' Tasks give results and errors, and own what they are given
class Res
	private var h as Handle
	var id = 0 as Int32
	unsafe function Res( n as Int32 )
		id = n
	endfunction
	function ~Res( )
		if id > 0 then
			std.io.PrintLn( "free " + id as String )
		endif
	endfunction
endclass
class NotEven
	var n = 0 as Int64
	var why = ""
	function NotEven( n as Int64 )
		self.n = n
		why = "é is not even " + n as String
	endfunction
	function Message( ) as String
		return why
	endfunction
endclass
function Fib( n as Int64 ) as Int64
	if n < 2 then
		return n
	endif
	return Fib( n - 1 ) + Fib( n - 2 )
endfunction
function ForkFib( n as Int64 ) as Int64
	if n < 12 then
		return Fib( n )
	endif
	var a = std.task.Run( function( ) ForkFib( n - 1 ) )
	var b = ForkFib( n - 2 )
	return std.task.Wait( a ) + b
endfunction
function Half( n as Int64 ) as Int64
	if n % 2 = 1 then
		throw NotEven( n )
	endif
	return n / 2
endfunction
function Hello( ) as String
	return "héllo from a function"
endfunction
function Main( args as String[] ) as Int32
	std.io.PrintLn( ForkFib( 24 ) as String )
	std.io.PrintLn( std.task.Wait( std.task.Run( Hello ) ) )
	' Many, with text that each has its own copy of
	var text = "naïve café"
	var sizes as Task( of Int64 )[]
	for i = 0 to 200
		sizes.Append( std.task.Run( function( ) text.Size( ) + i ) )
	next
	var total = 0
	while sizes.Size( ) > 0
		total = total + std.task.Wait( sizes.Pop( ) )
	wend
	std.io.PrintLn( total as String )
	' Errors go to whoever waits
	foreach n in { 8, 7 }
		var h = std.task.Run( function( ) Half( n ) )
		try
			std.io.PrintLn( "half " + std.task.Wait( h ) as String )
		catch( e as NotEven )
			std.io.PrintLn( "caught " + e.Message( ) )
		endtry
	next
	' Objects that cannot be copied go in and come out
	var r = Res( 1 )
	var moved = std.task.Run( function( ) as Res
		r.id = r.id + 1
		return Res( r.id + 10 )
	endfunction )
	var back = std.task.Wait( moved )
	std.io.PrintLn( "back " + back.id as String )
	' No result
	var done = std.task.Run( function( )
		std.io.PrintLn( "no result" )
	endfunction )
	std.task.Wait( done )
	' Dropped: errors and results are destroyed
	for i = 0 to 50
		var dropped = std.task.Run( function( ) Half( i ) )
		var words = std.task.Run( function( ) { "a", "b", i as String } )
	next
	std.io.PrintLn( "end" )
	return 0
endfunction

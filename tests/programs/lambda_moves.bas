' EXPECT: exit 0
' OUTPUT: made 1
' OUTPUT: kept 2
' OUTPUT: param 6
' OUTPUT: free 3
' OUTPUT: both 5
' OUTPUT: called 5
' OUTPUT: s is still here
' OUTPUT: 4 2 4
' OUTPUT: later 6
' OUTPUT: after
' OUTPUT: loop 11
' OUTPUT: free 11
' OUTPUT: loop 12
' OUTPUT: free 12
' OUTPUT: end
' OUTPUT: free 20
' OUTPUT: free 6
' OUTPUT: free 5
' OUTPUT: free 1
' OUTPUT: free 4
' OUTPUT: free 2
' Variables that move into a lambda that leaves the function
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
class Job( of F )
	private var f as F[]
	function Job( work as F )
		f.Append( work )
	endfunction
	function Run( ) as Int32
		return f[0]( )
	endfunction
endclass
function Keep( of F )( f as F ) as Job( of F )
	return Job( of F )( f )
endfunction
function Make( n as Int32 )
	var r = Res( n )
	return function( ) as Int32
		return r.id
	endfunction
endfunction
function FromParam( r as Res )
	return Keep( function( ) as Int32
		return r.id * 2
	endfunction )
endfunction
function Compose( f, g )
	return function( )
		return f( ) + g( )
	endfunction
endfunction
function Call( f ) as Int32
	return f( )
endfunction
function Main( args as String[] ) as Int32
	var made = Make( 1 )
	std.io.PrintLn( "made " + made( ) as String )
	var r = Res( 2 )
	var kept = Keep( function( ) as Int32
		return r.id
	endfunction )
	std.io.PrintLn( "kept " + kept.Run( ) as String )
	std.io.PrintLn( "param " + FromParam( Res( 3 ) ).Run( ) as String )
	var both = Compose( made, Make( 4 ) )
	std.io.PrintLn( "both " + both( ) as String )
	var s = Res( 5 )
	std.io.PrintLn( "called " + Call( function( ) as Int32
		return s.id
	endfunction ) as String )
	std.io.PrintLn( "s is still here" )
	var total = 0 as Int32
	var words = { "a", "b" }
	var add = function( ) as Int32
		total = total + 1
		words.Append( "c" )
		return words.Size( ) as Int32
	endfunction
	add( )
	std.io.PrintLn( add( ) as String + " " + total as String + " " + words.Size( ) as String )
	var t = Res( 6 )
	var later = function( ) as Int32
		return t.id
	endfunction
	var k2 = Keep( later )
	std.io.PrintLn( "later " + k2.Run( ) as String )
	var name = "before"
	var see = function( ) as String
		return name
	endfunction
	name = "after"
	std.io.PrintLn( see( ) )
	for i = 1 to 3
		var u = Res( ( i + 10 ) as Int32 )
		var j = Keep( function( ) as Int32
			return u.id
		endfunction )
		std.io.PrintLn( "loop " + j.Run( ) as String )
	next
	var maybe = Res( 20 )
	if args.Size( ) > 100 then
		var gone = Keep( function( ) as Int32
			return maybe.id
		endfunction )
	endif
	var o = std.Some( function( ) as Int32
		return 9
	endfunction )
	std.io.PrintLn( "end" )
	return 0
endfunction

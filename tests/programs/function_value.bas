' EXPECT: exit 0
' OUTPUT: 108 4 64
' OUTPUT: false true
' OUTPUT: call 1, total 5
' OUTPUT: 42 42
' OUTPUT: call 2, total 5
' OUTPUT: 10 6
' OUTPUT: 4 14
' OUTPUT: 21 hi!!
' OUTPUT: caught bad 2
' OUTPUT: 7
' OUTPUT: -5 -10 12
' std.Function( of function( ... ) ) holds any callable of one signature, so
' different lambdas can be in one array
alias Handler = std.Function( of function( Int64 ) as Int64 )

class Counter
	var total = 0 as Int64

	operator ()( x as Int64 )
		std.io.println( "call {}, total {}", x, total )
	endoperator
endclass

class Holder
	var on as std.Function( of function( Int64 ) )
	var other as std.Function( of function( Int64 mutable ) )
endclass

function Half( x as Int64 ) as Int64
	return x / 2
endfunction

function Bump( x as Int64 mutable )
	x = x + 1
endfunction

function Times( n as Int64 ) as Handler
	return function( x ) x * n
endfunction

function Compose( a as Handler, b as Handler ) as Handler
	return function( x ) a( b( x ) )
endfunction

function Twice( of T )( f as std.Function( of function( T ) as T ), x as T ) as T
	return f( f( x ) )
endfunction

function Fail( x as Int64 ) as Int64
	if x > 0 then
		throw "bad"
	endif
	return x
endfunction

function Seven( ) as Int64
	return 7
endfunction

' A std.Function cannot be a constant, but one can be used to work one out
function Worked( ) as Int64
	var f = std.Function( of function( ) as Int64 )( Seven )
	return f( )
endfunction

const Answer = Worked( )

function Narrow( x as Int64 ) as Int8
	return x as Int8
endfunction

function Main( ) as Int32
	var offset = 100
	var handlers as Handler[]
	handlers.append( function( x as Int64 ) x + offset )
	handlers.append( Half )
	handlers.append( function( x ) x * x )
	std.io.println( "{} {} {}", handlers[0]( 8 ), handlers[1]( 8 ), handlers[2]( 8 ) )

	var empty as Handler
	std.io.println( "{} {}", empty.has_value( ), handlers[0].has_value( ) )

	var holder = Holder( )
	var counter = Counter( )
	counter.total = 5
	holder.on = counter
	holder.on( 1 )
	holder.other = Bump
	var value = 41 as Int64
	holder.other( value )
	std.io.println( "{} {}", value, Times( 3 )( 14 ) )
	var copy = holder
	copy.on( 2 )

	var list = { Times( 2 ), function( x ) x + 1 } as Handler[]
	std.io.println( "{} {}", list[0]( 5 ), list[1]( 5 ) )

	var add = Handler( function( x ) x + 1 )
	var both = Compose( add, add )
	both = Compose( both, both )
	std.io.println( "{} {}", both( 0 ), both( 10 ) )

	var doubled = Twice( std.Function( of function( Int64 ) as Int64 )( function( x ) x + 1 ), 19 )
	var shout = std.Function( of function( String ) as String )( function( s ) s + "!" )
	std.io.println( "{} {}", doubled, Twice( shout, "hi" ) )

	var failing = Handler( Fail )
	try
		_ = failing( 1 )
	catch( e as String )
		std.io.println( "caught {} {}", e, add( 1 ) )
	endtry
	std.io.println( "{}", Answer )

	' A callable can take a wider type and give a narrower one
	alias Widen = std.Function( of function( Int8 ) as Int64 )
	var twice = 2
	var widened = { Widen( Narrow ), function( x as Int64 ) ( x * twice ) as Int8, function( x ) x } as Widen[]
	std.io.println( "{} {} {}", widened[0]( -5i8 ), widened[1]( -5i8 ), widened[2]( 12i8 ) )
	return 0
endfunction

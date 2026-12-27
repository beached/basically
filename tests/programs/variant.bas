' EXPECT: exit 0
' OUTPUT: null
' OUTPUT: 'hello world'
' OUTPUT: true 'hello world'
' OUTPUT: [1.5;'two!';null;] 3
' OUTPUT: ['changed.';'two!';null;['deeper';];]
' OUTPUT: items 4
' OUTPUT: false
' OUTPUT: temporary
' OUTPUT: switched!
' OUTPUT: ok 8
' OUTPUT: err negative
' OUTPUT: ok 14
' OUTPUT: green
' OUTPUT: dot 10 0
' OUTPUT: fixed 1 20 3
' OUTPUT: name
' OUTPUT: origin 3 4
' OUTPUT: null 'constant'
Variant Json
	Null
	Flag as Boolean
	Number as Float64
	Text as String
	Items as Json[]

	function size() as Int64
		switch self
		case Json.Items( items )
			return items.size()
		case Json.Null
			return 0
		default
			return 1
		endswitch
	endfunction

	operator as String
		switch self
		case Json.Null
			return "null"
		case Json.Flag( b )
			return std.format( "{}", b )
		case Json.Number( n )
			return std.format( "{}", n )
		case Json.Text( s )
			return std.format( "'{}'", s )
		case Json.Items( items )
			var out = "["
			foreach item in items
				out = out + (item as String) + ";"
			next
			return out + "]"
		endswitch
	endoperator
endvariant

variant Result( of T, E )
	Ok as T
	Err as E
endvariant

variant Color
	Red
	Green
	Blue
endvariant

class Point
	var x as Int64
	var y as Int64
endclass

variant Shape
	Dot as Point
	Name as String
	Fixed as Int64[const 3]
endvariant

function classify( n as Int64 ) as Result( of Int64, String )
	if n < 0 then
		return Result( of Int64, String ).Err( "negative" )
	endif
	return Result( of Int64, String ).Ok( n * 2 )
endfunction

const origin = Shape.Dot( Point( 3, 4 ) )
const nothing = Json.Null
const greeting = Json.Text( "constant" )

function Main( ) as Int32
	var v as Json
	std.io.println( "{}", v as String )
	v = Json.Text( "hello" + " world" )
	std.io.println( "{}", v as String )
	var copy = v
	v = Json.Flag( true )
	std.io.println( "{} {}", v as String, copy as String )

	var list = Json.Items( {Json.Number( 1.5 ), Json.Text( "two" + "!" ), Json.Null} )
	std.io.println( "{} {}", list as String, list.size() )
	switch list
	case Json.Items( items mutable )
		items.append( Json.Items( {Json.Text( "deep" + "er" )} ) )
		items[0] = Json.Text( "changed" + "." )
	default
		std.io.println( "wrong" )
	endswitch
	std.io.println( "{}", list as String )

	if list is Json.Items( items ) then
		std.io.println( "items {}", items.size() )
	else
		std.io.println( "not items" )
	endif
	if list is Json.Null then
		std.io.println( "wrong" )
	endif

	if v is Json.Flag( flag mutable ) then
		flag = false
	endif
	std.io.println( "{}", v as String )

	if Json.Text( "temp" + "orary" ) is Json.Text( t ) then
		std.io.println( "{}", t )
	endif

	switch Json.Text( "switched" + "!" )
	case Json.Text( t )
		std.io.println( "{}", t )
	default
		std.io.println( "wrong" )
	endswitch

	var all = {classify( 4 ), classify( -1 )}
	all.append( classify( 7 ) )
	foreach r in all
		switch r
		case Result( of Int64, String ).Ok( value )
			std.io.println( "ok {}", value )
		case Result( of Int64, String ).Err( why )
			std.io.println( "err {}", why )
		endswitch
	next

	var c = Color.Green
	switch c
	case Color.Red, Color.Blue
		std.io.println( "wrong" )
	case Color.Green
		std.io.println( "green" )
	endswitch

	var s as Shape
	if s is Shape.Dot( p mutable ) then
		p.x = 10
	endif
	if s is Shape.Dot( p ) then
		std.io.println( "dot {} {}", p.x, p.y )
	endif
	s = Shape.Fixed( {1, 2, 3} )
	if s is Shape.Fixed( a mutable ) then
		a[1] = 20
		std.io.println( "fixed {} {} {}", a[0], a[1], a[2] )
	endif
	s = Shape.Name( "na" + "me" )
	var shapes as Shape[]
	shapes.resize( 3 )
	shapes[1] = s
	if shapes[1] is Shape.Name( name ) then
		std.io.println( "{}", name )
	endif
	switch origin
	case Shape.Dot( p )
		std.io.println( "origin {} {}", p.x, p.y )
	default
		std.io.println( "wrong" )
	endswitch
	std.io.println( "{} {}", nothing as String, greeting as String )
	return 0
endfunction

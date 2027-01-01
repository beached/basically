' EXPECT: exit 0
' OUTPUT: a 8080 false none
' OUTPUT: b 1 false x
' OUTPUT: {"host":"b","port":1,"note":"x"}
' OUTPUT: 3 4
' OUTPUT: {"width":3,"height":4,"area":12}
' OUTPUT: ann 42
' OUTPUT: {"who":"ann","years":42}
' OUTPUT: 7 9
' OUTPUT: 5 6 5
' OUTPUT: 2.5 2.5
' OUTPUT: {"id":3,"secret":"s"}
' OUTPUT: unexpected_token
' OUTPUT: missing_member
' OUTPUT: not a percentage
' A std.json.Mapping block, ignored, default_value, a class with private
' members and use, read and written
import std.json

class Connection
	var host as String
	@std.json.default_value( 8080 ) var port as Int32
	@std.json.ignored @std.json.default_value( false ) var processed as Boolean
	@std.json.default_value( "none" ) var note as Optional( of String )
endclass

' Its members are written by the block, which is its own names and order
class Rect
	var width = 0
	var height = 0
endclass

customize std.json.Mapping( of Rect )
	member width
	member height

	function area( r as Rect ) as Int64
		return r.width * r.height
	endfunction
endcustomize

' Private members and a constructor need a construct
class Person
	private var name as String
	private var age as Int64

	function Person( name as String, age as Int64 )
		self.name = name
		self.age = age
	endfunction

	function show( )
		std.io.println( "{} {}", name, age )
	endfunction
endclass

customize std.json.Mapping( of Person )
	@std.json.name( "who" ) member name
	@std.json.name( "years" ) member age

	function construct( name as String, age as Int64 ) as Person
		return Person( name, age )
	endfunction
endcustomize

class Point
	var x = 0
	var y = 0
endclass

customize std.json.Mapping( of Point ) as Short
	@std.json.name( "a" ) member x
	@std.json.name( "b" ) member y
endcustomize

class Segment
	var from_point as Point
	@std.json.use( of Short )( ) var to_point as Point
	var other as Point[]
endclass

class Weights
	@std.json.default_value( 2.5 ) var a as Float64
	@std.json.default_value( 2.5 ) var b as Float32
endclass

@std.json.reflect_all
class Vault
	private var id = 0
	private var secret = ""

	function Vault( )
	endfunction

	function Vault( id as Int64, secret as String )
		self.id = id
		self.secret = secret
	endfunction
endclass

' With no member lines, the members are read, and construct makes the class
customize std.json.Mapping( of Vault )
	function construct( id as Int64, secret as String ) as Vault
		return Vault( id, secret )
	endfunction
endcustomize

' construct checks what it is given
class Percent
	private var value = 0

	function Percent( )
	endfunction

	function Percent( value as Int64 )
		self.value = value
	endfunction
endclass

class BadPercent
endclass

customize std.json.Mapping( of Percent )
	member value

	function construct( value as Int64 ) as Percent
		if value < 0 or value > 100 then
			throw BadPercent( )
		endif
		return Percent( value )
	endfunction
endcustomize

function show( readonly c as Connection )
	var note = "none"
	if c.note.has_value( ) then
		note = c.note.value( )
	endif
	std.io.println( "{} {} {} {}", c.host, c.port, c.processed, note )
endfunction

function Main( ) as Int32
	show( std.json.from_json( Connection, "{\"host\":\"a\"}" ) )
	' An ignored member has no key, so one in the text is passed over
	var full = std.json.from_json( Connection, "{\"processed\":true,\"note\":\"x\",\"port\":1,\"host\":\"b\"}" )
	show( full )
	std.io.println( std.json.to_json( full ) )

	var r = std.json.from_json( Rect, "{\"area\":99,\"height\":4,\"width\":3}" )
	std.io.println( "{} {}", r.width, r.height )
	std.io.println( std.json.to_json( r ) )

	var p = std.json.from_json( Person, "{\"years\":42,\"who\":\"ann\"}" )
	p.show( )
	std.io.println( std.json.to_json( p ) )

	var short = std.json.from_json( Point, "{\"b\":9,\"a\":7}", Short )
	std.io.println( "{} {}", short.x, short.y )

	var seg = std.json.from_json( Segment, "{\"from_point\":{\"x\":5,\"y\":0},\"to_point\":{\"a\":6,\"b\":0},\"other\":[{\"x\":5,\"y\":1}]}" )
	std.io.println( "{} {} {}", seg.from_point.x, seg.to_point.x, seg.other[0].x )

	var w = std.json.from_json( Weights, "{}" )
	std.io.println( "{} {}", w.a, w.b )

	std.io.println( std.json.to_json( std.json.from_json( Vault, "{\"secret\":\"s\",\"id\":3}" ) ) )

	' A default does not make null a value
	try
		_ = std.json.from_json( Connection, "{\"host\":\"a\",\"port\":null}" )
	catch( e as std.json.ParseError )
		std.io.println( e.reason )
	endtry
	try
		_ = std.json.from_json( Vault, "{\"id\":3}" )
	catch( e as std.json.ParseError )
		std.io.println( e.reason )
	endtry
	try
		_ = std.json.from_json( Percent, "{\"value\":101}" )
	catch( _ as BadPercent )
		std.io.println( "not a percentage" )
	endtry
	return 0
endfunction

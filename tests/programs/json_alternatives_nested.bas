' EXPECT: exit 0
' OUTPUT: {"bar":{"b":{"f":1}},"foo":{"f":1}}
' OUTPUT: 5 6
' OUTPUT: {"b":{"x":1}} {"bar":{"b":{"x":1}},"foo":{"x":1}}
' OUTPUT: {"s":{"f":1}}
' OUTPUT: {"count":{"f":1}}
' An alternative given at the call applies at any depth, also under a member that
' uses another one, and a member's use( of ) opts in a class with private members
import std.json

class Foo
	var x = 1
endclass

class Bar
	var foo = Foo( )
endclass

customize std.json.Mapping( of Foo ) as ShortFoo
	@std.json.name( "f" ) member x
endcustomize

customize std.json.Mapping( of Bar ) as ShortBar
	@std.json.name( "b" ) member foo
endcustomize

class Box
	@std.json.use( of ShortBar )( ) var bar = Bar( )
	var foo = Foo( )
endclass

class Own
	@std.json.use( of ShortFoo )( ) var s = Foo( )
endclass

class Hidden
	@std.json.use( of ShortFoo )( ) var count = Foo( )
	private var secret = 2
endclass

function Main( ) as Int32
	std.io.println( std.json.to_string( Box( ), ShortFoo ) )

	var box = std.json.parse( Box, "{\"bar\":{\"b\":{\"f\":5}},\"foo\":{\"f\":6}}", ShortFoo )
	std.io.println( "{} {}", box.bar.foo.x, box.foo.x )

	std.io.println( "{} {}", std.json.to_string( Bar( ), ShortBar ), std.json.to_string( Box( ) ) )
	std.io.println( std.json.to_string( Own( ) ) )
	std.io.println( std.json.to_string( Hidden( ) ) )
	return 0
endfunction

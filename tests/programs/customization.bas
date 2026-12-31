' EXPECT: exit 0
' OUTPUT: 0
' OUTPUT: 4 0
' OUTPUT: lib: point 3
' OUTPUT: lib: Int64
' OUTPUT: seen by the library
' OUTPUT: class block
' OUTPUT: name mine
' OUTPUT: 2 100 200 8 int 3 7
' OUTPUT: 3 5 10 4 narrow 3 7
' OUTPUT: 8 102 8 5
' OUTPUT: int:4 str:9 9
' OUTPUT: 8 3 5
' OUTPUT: width=1;y=2;private secret=s;
' OUTPUT: z=3;
' OUTPUT: true false false
' OUTPUT: w=1;y=2;private secret=s;
' OUTPUT: w=1;y=2;private secret=s;w=1;y=2;private secret=s;
' OUTPUT: 2 3 4 3 8
' OUTPUT: true true Foo false
' OUTPUT: 11 12 2

class Tag
	var text = ""
endclass

class Point
	var x = 3
	var y = 2
endclass

customizable class Hashing( of T )
	function hash( value as T ) as UInt64

	function hash_pair( lhs as T, rhs as T ) as UInt64
		return hash( lhs ) ^ hash( rhs )
	endfunction
endclass

customize Hashing( of Point )
	function hash( value as Point ) as UInt64
		return mix( value.x, value.y )
	endfunction

	private function mix( a as Int64, b as Int64 ) as UInt64
		return std.hash( a ) ^ ( std.hash( b ) << 1 )
	endfunction
endcustomize

customizable class Counter( of T )
	private var by as Int64
	private var count = 0
	private var last = Optional( of T )( )
	alias Data
	alias Source = T

	function add( value as Source )
		count = count + by
		last = Optional( of T )( value )
	endfunction

	function total( ) as Int64
		return count
	endfunction
endclass

customize Counter( of String )
	private var by = 2
	alias Data = Int64
endcustomize

namespace show
	customizable class Text( of T )
		function render( _ as T ) as String
			return std.refl.typename( std.refl.value( T ) )
		endfunction
	endclass

	function marks( value ) as String
		var result = ""
		foreach a in std.refl.annotations( show.Text( of std.refl.typeof( value ) ) )
			result.append( a.text )
		next
		return result
	endfunction

	function it( value ) as String
		var t as show.Text( of std.refl.typeof( value ) )
		return t.render( value )
	endfunction
endnamespace

@Tag( "seen by the library" )
customize show.Text( of Point )
	function render( value as Point ) as String
		return $"point {value.x}"
	endfunction
endcustomize

customizable class Marked( of T )
	var count = 0

	function name( ) as String

	function other( ) as String
		return "o"
	endfunction
endclass

@Tag( "block" )
customize Marked( of Int64 )
	@Tag( "mine" )
	function name( ) as String
		return "n"
	endfunction
endcustomize

customizable class Codec( of T )
	const version as Int64
	const limit = 100
	const bytes = std.refl.sizeof( T )
	const twice = limit * 2
	const name as String
	const table = { 1, 2, 3 }
	const small as Int32 = 7

	function info( ) as String
		return $"{version} {limit} {twice} {bytes} {name} {table[2]} {small}"
	endfunction
endclass

customize Codec( of Int64 )
	const version = 2
	const name = "int"
endcustomize

customize Codec( of Int32 )
	const version = 3
	const limit = 5
	const name = "narrow"
	const extra = version + limit

	function own( ) as Int64
		return extra
	endfunction
endcustomize

function read( C as Type const ) as Int64
	return C.version + C.limit
endfunction

namespace fmt
	customizable class Style( of T )
		const width = 4
		const prefix as String
	endclass

	function it( value ) as String
		alias S = fmt.Style( of std.refl.typeof( value ) )
		return $"{S.prefix}:{S.width}"
	endfunction
endnamespace

customize fmt.Style( of Int64 )
	const prefix = "int"
endcustomize

customize fmt.Style( of String )
	const prefix = "str"
	const width = 9
endcustomize

namespace pick
	function is_whole( T as Type const ) as Boolean
		return T is Int32 or T is Int64
	endfunction

	customizable class Doubler( of T )
		' The WHERE applies to every block's twice
		function twice( of U )( v as U ) as U where is_whole( U )
		function same( v as T ) as T
	endclass

	function run( x ) as Int64
		var d as pick.Doubler( of std.refl.typeof( x ) )
		return d.twice( x )
	endfunction
endnamespace

' Not the one that the WHERE of pick.Doubler names
function is_whole( _ as Type const ) as Boolean
	return False
endfunction

customize pick.Doubler( of Int64 )
	function twice( of U )( v as U ) as U
		return v + v
	endfunction

	' A WHERE that the block adds
	function same( v as Int64 ) as Int64 where is_whole( Int64 ) or True
		return v
	endfunction
endcustomize

namespace js
	class Key
		var value = ""
	endclass

	customizable class Mapping( of T )
	endclass

	function key( M as Type const, member as String ) as String
		var result = member
		foreach line in std.refl.member_lines( M )
			if line.name = member then
				foreach a in std.refl.annotations( line, js.Key )
					result = a.value
				next
			endif
		next
		return result
	endfunction

	function write( value ) as String
		alias T = std.refl.typeof( value )
		alias M = js.Mapping( of T )
		var out = ""
		foreach m in std.refl.members( T )
			out = out + $"{js.key( M, m.name )}={std.refl.member( value, m )};"
		next
		' Private members that the block names
		foreach line in std.refl.member_lines( M )
			when std.refl.is_private( line ) then
				out = out + $"private {line.name}={std.refl.member( value, line )};"
			endwhen
		next
		return out
	endfunction

	function write_with( M as Type const, value ) as String
		var out = ""
		foreach m in std.refl.members( std.refl.typeof( value ) )
			out = out + $"{js.key( M, m.name )}={std.refl.member( value, m )};"
		next
		foreach line in std.refl.member_lines( M )
			when std.refl.is_private( line ) then
				out = out + $"private {line.name}={std.refl.member( value, line )};"
			endwhen
		next
		return out
	endfunction

	' Writes each of the values that the alternative is for
	function write_each( M as Type const, values ) as String
		alias Subject = std.refl.customized_type( M )
		var out = ""
		foreach v in values
			when std.refl.typeof( v ) is Subject then
				out = out + js.write_with( M, v )
			endwhen
		next
		return out
	endfunction
endnamespace

class Foo
	var x = 1
	var y = 2
	private var secret = "s"
endclass

class Bare
	var z = 3
endclass

customize js.Mapping( of Foo )
	@js.Key( "width" ) member x
	member secret
endcustomize

customize js.Mapping( of Foo ) as ShortFoo
	@js.Key( "w" ) member x
	member secret
endcustomize

customizable class Limit( of T )
	const limit = 1

	function get( ) as Int64
		return limit
	endfunction
endclass

namespace app
	customize Limit( of Foo ) as Two
		const limit = 2
		const extra = 8
	endcustomize
endnamespace

customize Limit( of Foo ) as Three
	const limit = 3
endcustomize

customize Limit( of Foo )
	const limit = 4
endcustomize

customize Limit( of Bare ) as BareLimit
endcustomize

customizable class Scaled( of T )
	' Required: every block has to have it
	macro scale( ) as Int64

	macro offset( ) as Int64
		return 10
	endmacro

	function get( ) as Int64
		return self.scale( ) + self.offset( )
	endfunction
endclass

customize Scaled( of Int64 )
	macro scale( ) as Int64
		return 1
	endmacro
endcustomize

customize Scaled( of Int32 )
	macro scale( ) as Int64
		return 2
	endmacro
endcustomize

customize Scaled( of String )
	macro scale( ) as Int64
		return 1
	endmacro

	macro offset( ) as Int64
		return 1
	endmacro
endcustomize

function Main( ) as Int32
	var p as Point
	var hashing as Hashing( of Point )
	std.io.println( hashing.hash_pair( p, p ) )

	var counter as Counter( of String )
	counter.add( "a" )
	counter.add( "b" )
	var data as Counter( of String ).Data
	std.io.dumpln( " ", counter.total( ), data )

	std.io.println( "lib: {}", show.it( p ) )
	std.io.println( "lib: {}", show.it( 5 ) )
	std.io.println( show.marks( p ) )

	alias M = Marked( of Int64 )
	foreach a in std.refl.annotations( M, Tag )
		std.io.println( "class {}", a.text )
	next
	foreach m in std.refl.members( M )
		foreach a in std.refl.annotations( m, Tag )
			std.io.println( "{} {}", m.name, a.text )
		next
	next
	foreach m in std.refl.member_functions( M )
		foreach a in std.refl.annotations( m, Tag )
			std.io.println( "{} {}", m.name, a.text )
		next
	next
	var int64s as Codec( of Int64 )
	var int32s as Codec( of Int32 )
	std.io.println( int64s.info( ) )
	std.io.println( int32s.info( ) )
	alias Narrow = Codec( of Int32 )
	std.io.dumpln( " ", int32s.own( ), read( Codec( of Int64 ) ), read( Narrow ), Narrow.limit )
	alias Text = fmt.Style( of String )
	var cells as Int64[const Text.width]
	std.io.dumpln( " ", fmt.it( 5 ), fmt.it( "a" ), cells.size( ) )
	var doubler as pick.Doubler( of Int64 )
	std.io.dumpln( " ", pick.run( 4 ), doubler.same( 3 ), doubler.same( 5 ) )
	std.io.println( js.write( Foo( ) ) )
	std.io.println( js.write( Bare( ) ) )
	std.io.dumpln( " ", std.refl.is_customized( js.Mapping( of Foo ) ),
	               std.refl.is_customized( js.Mapping( of Bare ) ), std.refl.is_customized( Int64 ) )
	std.io.println( js.write_with( ShortFoo, Foo( ) ) )
	std.io.println( js.write_each( ShortFoo, { Foo( ), Foo( ) } ) )
	var two as app.Two
	var three as Three
	var four as Limit( of Foo )
	std.io.dumpln( " ", two.get( ), three.get( ), four.get( ), Three.limit, app.Two.extra )
	' An alternative does not opt its type in
	std.io.dumpln( " ", std.refl.is_customized( ShortFoo ), std.refl.is_instantiation_of( ShortFoo, js.Mapping ),
	               std.refl.typename( std.refl.customized_type( ShortFoo ) ),
	               std.refl.is_customized( Limit( of Bare ) ) )
	var scaled_int as Scaled( of Int64 )
	var scaled_narrow as Scaled( of Int32 )
	var scaled_text as Scaled( of String )
	std.io.dumpln( " ", scaled_int.get( ), scaled_narrow.get( ), scaled_text.get( ) )
	return 0
endfunction

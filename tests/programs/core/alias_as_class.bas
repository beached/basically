' EXPECT: exit 0
' OUTPUT: 5 6 7 3 3
' OUTPUT: true false 1
' OUTPUT: 9 4 3
' OUTPUT: 2 5

' An ALIAS that only renames a generic class, ALIAS A( of T ) = B( of T ), is
' the class by another name everywhere the class can be written
namespace shapes
	class Holder( of T )
		var held as T

		const limit = 3
	endclass

	class Flag
		const limit = 2
	endclass
endnamespace

alias Holder( of T ) = shapes.Holder( of T )

alias Again( of T ) = Holder( of T )

alias Flag = shapes.Flag

alias Box( of T ) = std.Box( of T )

namespace app
	alias Mine( of T ) = shapes.Holder( of T )

	class Holder( of T )
		var other = 9
	endclass

	function run( )
		var a = Holder( of Int64 )( )
		var b = Mine( of Int64 )( 4 )
		std.io.dumpln( " ", a.other, b.held, shapes.Holder.limit )
	endfunction
endnamespace

customizable class Depth( of T )
	function count( ) as Int64
		return 0
	endfunction
endclass

customize( of V ) Depth( of Holder( of V ) )
	function count( ) as Int64
		return 1
	endfunction
endcustomize

function is_holder( value ) as Boolean
	when std.refl.is_instantiation_of( std.refl.typeof( value ), Holder ) then
		return true
	else
		return false
	endwhen
endfunction

function Main( ) as Int32
	var a = Holder( of Int64 )( 5 )
	var b = Again( of Int64 )( 6 )
	var c = app.Mine( of Int64 )( 7 )
	std.io.dumpln( " ", a.held, b.held, c.held, Holder.limit, Again.limit )
	var d = shapes.Holder( of Int64 )( 1 )
	std.io.dumpln( " ", is_holder( d ), is_holder( 1 ), Depth( of shapes.Holder( of Int64 ) )( ).count( ) )
	app.run( )
	var e = Box( of Int64 )( 5 )
	std.io.dumpln( " ", Flag.limit, e.value( ) )
	return 0
endfunction

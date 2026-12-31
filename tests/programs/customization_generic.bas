' EXPECT: exit 0
' Generic CUSTOMIZE blocks, customize( of T )
' OUTPUT: box of Int64 0 2
' OUTPUT: exact string box 1
' OUTPUT: array of Int64 1
' OUTPUT: string keyed Float64 1
' OUTPUT: default 1
' OUTPUT: ring of 4 1
' OUTPUT: whole 1
' OUTPUT: default 1

class Box( of T )
	var value as T
endclass

class Pair( of A, B )
	var a as A
	var b as B
endclass

class Ring( of T, N as Int64 const )
	var data as T[const N]
endclass

customizable class Show( of T )
	const depth = 1
	private var last = Optional( of T )( )
	alias Item = T

	function name( ) as String
		return "default"
	endfunction

	function keep( value as T ) as String
		last = Optional( of T )( value )
		return $"{self.name( )} {depth}"
	endfunction
endclass

customize( of T ) Show( of Box( of T ) )
	const depth = 2
	var items as T[]

	function name( ) as String
		var x as T
		return $"box of {std.refl.typename( T )} {x}"
	endfunction
endcustomize

customize Show( of Box( of String ) )
	function name( ) as String
		return "exact string box"
	endfunction
endcustomize

customize( of E ) Show( of E[] )
	function name( ) as String
		return $"array of {std.refl.typename( E )}"
	endfunction
endcustomize

customize( of V ) Show( of Pair( of String, V ) )
	function name( ) as String
		return $"string keyed {std.refl.typename( V )}"
	endfunction
endcustomize

customize( of T, N as Int64 const ) Show( of Ring( of T, N ) )
	function name( ) as String
		return $"ring of {N}"
	endfunction
endcustomize

function IsWhole( T as Type const ) as Boolean
	return T is Int32 or T is Int64
endfunction

customize( of T ) Show( of T ) where IsWhole( T )
	function name( ) as String
		return "whole"
	endfunction
endcustomize

function show( value ) as String
	var s as Show( of std.refl.typeof( value ) )
	return s.keep( value )
endfunction

function Main( ) as Int32
	std.io.println( show( Box( of Int64 )( 1 ) ) )
	std.io.println( show( Box( of String )( "a" ) ) )
	std.io.println( show( { 1, 2 } ) )
	var p as Pair( of String, Float64 )
	std.io.println( show( p ) )
	var q as Pair( of Int64, Float64 )
	std.io.println( show( q ) )
	var r as Ring( of Int64, 4 )
	std.io.println( show( r ) )
	std.io.println( show( 5 ) )
	std.io.println( show( "x" ) )
	return 0
endfunction

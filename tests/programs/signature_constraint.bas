' EXPECT: exit 0
' OUTPUT: 0 5
' OUTPUT: true false false
' OUTPUT: element other
' OUTPUT: 3 none
' OUTPUT: 1 false
' OUTPUT: 7 true false
' OUTPUT: made 2 plain
' OUTPUT: 4 -1
' OUTPUT: 12 text
' T.Name in a signature says that T has a Name, as a WHERE would
class Has
	alias Element = Int32
	alias Rules = Inner
	const limit = 3
endclass

class Inner
	alias Unit = Int64
endclass

class Point
	var x = 1
endclass

function Zero( T as Type const ) as T.Element
	return T.Element( )
endfunction

function Start( T as Type const ) as T.Element
	return T.Element( )
endfunction

function Start( T as Type const ) as T where not std.refl.is_valid( Zero( T ) )
	return T( ) + 5
endfunction

function Kind( of T )( _ as T, _ as T.Element ) as String
	return "element"
endfunction

function Kind( _, _ ) as String
	return "other"
endfunction

' In what the result is worked out from, and through another ALIAS
function Unit( of T )( _ as T ) as std.refl.typeof( std.refl.value( T.Rules.Unit ) + 1 )
	return 3
endfunction

function Unit( _ ) as String
	return "none"
endfunction

class Holder( of T )
	var count = 1
	var how = "plain"

	function Holder( )
	endfunction

	function Holder( _ as T.Element, _ as T.Element )
		how = "made"
		count = 2
	endfunction

	' Only there for a T that has an Element
	function first( ) as T.Element
		return 7
	endfunction
endclass

' A CONST is not a type that is missing
function Limit( T as Type const, x as Int64[const T.limit] ) as Int64
	return x.size( ) + 1
endfunction

function Make( _ as Type const, text as String ) as String
	return text
endfunction

function Make( T as Type const, n as T.Element ) as T.Element
	return n * 2
endfunction

function Main( ) as Int32
	std.io.dumpln( " ", Start( Has ), Start( Int64 ) )
	std.io.dumpln( " ", std.refl.is_valid( Zero( Has ) ), std.refl.is_valid( Zero( Point ) ), std.refl.is_valid( Zero( Int64[] ) ) )
	std.io.dumpln( " ", Kind( Has( ), 1i32 ), Kind( Point( ), 1i32 ) )
	std.io.dumpln( " ", Unit( Has( ) ), Unit( Point( ) ) )
	var p as Holder( of Point )
	std.io.dumpln( " ", p.count, std.refl.is_valid( Holder( of Point )( 1, 2 ) ) )
	var h as Holder( of Has )
	std.io.dumpln( " ", h.first( ), std.refl.is_valid( h.first( ) ), std.refl.is_valid( p.first( ) ) )
	var m = Holder( of Has )( 1, 2 )
	std.io.dumpln( " ", m.how, m.count, p.how )
	std.io.dumpln( " ", Limit( Has, { 1, 2, 3 } ), -1 )
	std.io.dumpln( " ", Make( Has, 6 ), Make( Point, "text" ) )
	return 0
endfunction

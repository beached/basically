' EXPECT: exit 0
' OUTPUT: inline heap
' OUTPUT: 24 7
' OUTPUT: class int other
' OUTPUT: early late
' OUTPUT: abc!de
' OUTPUT: 8 4
' when picks statements and class members while compiling
const Level = 2

class Buffer( of T, N as Int64 const )
	when N <= 4 then
		var items as T[const N]

		function Kind( ) as String
			return "inline"
		endfunction
	else
		var items as T[]

		function Kind( ) as String
			return "heap"
		endfunction
	endwhen
endclass

class Info layout c
	var first as Int32
	when std.target.os <> "none" then
		var size as Int64
	elsewhen std.target.os = "none" then
		var size as Int32
	else
		var size as Int16
	endwhen
	var last as Int32
endclass

function Big( ) as Int64
	return 100
endfunction

class Sized
	when Big( ) > 50 then
		var value as Int64

		function Sized( )
			self.value = 7
		endfunction
	else
		var value as String
	endwhen
endclass

class Nested
	var a as Int32
	when Level > 0 then
		var b as Int32
		when Level > 1 then
			var c as Int32
		endwhen
		var d as Int32
	endwhen
	var e as Int32
endclass

function Describe( value ) as String
	when std.refl.isclass( std.refl.typeof( value ) ) then
		var kind = "class"
	elsewhen std.refl.typeof( value ) is Int64 then
		var kind = "int"
	else
		var kind = "other"
	endwhen
	return kind
endfunction

' What follows a when that returns is left out
function Early( T as Type const, _ as T ) as String
	when T is Int64 then
		return "early"
	endwhen
	return "late"
endfunction

function Main( ) as Int32
	var small as Buffer( of Int32, 2 )
	var large as Buffer( of Int32, 100 )
	std.io.println( "{} {}", small.Kind( ), large.Kind( ) )
	var info as Info
	var sized = Sized( )
	std.io.println( "{} {}", std.refl.sizeof( info ), sized.value )
	std.io.println( "{} {} {}", Describe( sized ), Describe( 5 ), Describe( 1.5 ) )
	std.io.println( "{} {}", Early( Int64, 1 ), Early( Int32, 2 ) )
	foreach m in std.refl.members( Nested )
		std.io.print( m.name )
		when m.name = "c" then
			std.io.print( "!" )
		endwhen
	next
	std.io.println( "" )
	' when is only a keyword on a line that ends with then
	var when = 3
	when Big( ) > 1 then
		var total = when + 1
	endwhen
	const local = Level * 3
	var twice = function( v as Int64 ) as Int64
		when local > 5 then
			return v * 2
		endwhen
		return v
	endfunction
	std.io.println( "{} {}", twice( 4 ), total )
	return 0
endfunction

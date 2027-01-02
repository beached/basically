' EXPECT: exit 0
' OUTPUT: lambda: l Int64 r Int64 -> Int64
' OUTPUT: untyped: l ? r ?
' OUTPUT: object: v Int64 -> Int64; v std.String -> std.String
' OUTPUT: name: v Int64 -> Int64
' OUTPUT: held: $p0 Int64 -> Int64
' OUTPUT: by type name: v Int64 -> Int64; v std.String -> std.String
' OUTPUT: capturing: x Int64 -> Int64
' OUTPUT: no result: text std.String
class Adder
	operator ()( v as Int64 ) as Int64
		return v + 1
	endoperator

	operator ()( v as String ) as String
		return v + "!"
	endoperator
endclass

function Twice( v as Int64 ) as Int64
	return v * 2
endfunction

function Describe( W as Type const ) as String
	var text = ""
	var count = 0
	foreach f in std.refl.overloads( W )
		if count > 0 then
			text = text + ";"
		endif
		count += 1
		foreach p in std.refl.parameters( f )
			when std.refl.has_type( p ) then
				text = text + " " + p.name + " " + std.refl.typename( p )
			else
				text = text + " " + p.name + " ?"
			endwhen
		next
		when std.refl.has_result( f ) then
			text = text + " -> " + std.refl.typename( std.refl.result_type( f ) )
		endwhen
	next
	return text
endfunction

function Show( readonly label as String, work )
	alias W = std.refl.typeof( work )
	std.io.println( "{}:{}", label, Describe( W ) )
endfunction

function Main( ) as Int32
	var offset = 3
	Show( "lambda", function( l as Int64, r as Int64 ) l + r )
	var untyped = function( l, r ) l + r
	alias U = std.refl.typeof( untyped )
	foreach f in std.refl.overloads( U )
		var text = ""
		foreach p in std.refl.parameters( f )
			when std.refl.has_type( p ) then
				text = text + " " + p.name + " typed"
			else
				text = text + " " + p.name + " ?"
			endwhen
		next
		std.io.println( "untyped:{}", text )
	next
	Show( "object", Adder( ) )
	Show( "name", Twice )
	var held = std.Function( of function( Int64 ) as Int64 )( Twice )
	Show( "held", held )
	std.io.println( "by type name:{}", Describe( Adder ) )
	Show( "capturing", function( x as Int64 ) x + offset )
	Show( "no result", function( text as String ) std.io.print( text ) )
	return 0
endfunction

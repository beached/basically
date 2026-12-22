' EXPECT: exit 0
' OUTPUT: Point Int32[] Int32 Int64
' OUTPUT: 1 1
' OUTPUT: TRUE TRUE FALSE TRUE
' OUTPUT: Point { x = 1.5 y = 2.5 }
' OUTPUT: 4 -1
' OUTPUT: 3
' OUTPUT: function Length
' OUTPUT: function Hidden
' OUTPUT: name as String
' OUTPUT: values as Int64[]
' OUTPUT: tagtag 6 3
' OUTPUT: is a Point
' OUTPUT: element Int32
' std.refl: typename, rank, hasmember (PRIVATE members only inside the class),
' typeof and elementtype as types, members and member_functions loops with
' CONTINUE and BREAK, assigning through std.refl.member, and an IF on a
' reflection query whose branch not taken is not checked
alias refl = std.refl

class Point
	var x = 1.5
	var y = 2.5
	private var secret = 7

	function Length( ) as Float64
		return x + y
	endfunction

	function Hidden( ) as Int64
		var n = 0
		foreach m in refl.members( Point )
			n = n + 1
		next
		return n
	endfunction
endclass

class Tagged
	var name = "tag"
	var count = 3 as Int32
	var values = { 1, 2 } as Int64[]
endclass

function Describe( value ) as String
	var text = refl.typename( value ) + " {"
	foreach m in refl.members( refl.typeof( value ) )
		text = text + " " + m.name + " = " + refl.member( value, m ) as String
	next
	return text + " }"
endfunction

function Size( value ) as Int64
	if refl.hasmember( value, "Length" ) then
		return value.Length( ) as Int64
	endif
	return -1
endfunction

function Main( args as String[] ) as Int32
	var p as Point
	var a = { 1, 2 } as Int32[]
	var t as refl.typeof( p )
	var e as refl.elementtype( refl.typeof( a ) )
	alias Ints = refl.typeof( a )
	std.io.PrintLn( refl.typename( p ) + " " + refl.typename( a ) + " " + refl.typename( e ) + " " + refl.typename( Int64 ) )
	std.io.PrintLn( refl.rank( Int32[] ) as String + " " + refl.rank( Ints ) as String )
	std.io.PrintLn( refl.hasmember( p, "x" ) as String + " " + refl.hasmember( p, "Length" ) as String + " " + refl.hasmember( p, "secret" ) as String + " " + refl.hasmember( a, "Size" ) as String )
	std.io.PrintLn( Describe( p ) )
	var tg as Tagged
	tg.values = { 4, 5 }
	std.io.PrintLn( Size( p ) as String + " " + Size( 5 ) as String )
	std.io.PrintLn( p.Hidden( ) as String )
	foreach f in refl.member_functions( Point )
		std.io.PrintLn( "function " + f.name )
	next
	foreach m in refl.members( Tagged )
		if m.name = "count" then
			continue
		endif
		std.io.PrintLn( m.name + " as " + refl.typename( m ) )
		var copy as refl.typeof( m )
		if m.name = "values" then
			break
		endif
	next
	foreach m in refl.members( Tagged )
		if refl.typename( m ) = "Int64[]" then
			refl.member( tg, m ).Append( 6 )
		else
			refl.member( tg, m ) = refl.member( tg, m ) + refl.member( tg, m )
		endif
	next
	std.io.PrintLn( tg.name + " " + tg.count as String + " " + tg.values.Size( ) as String )
	if refl.typename( p ) = "Point" then
		std.io.PrintLn( "is a Point" )
	else
		p.NoSuchThing( )
	endif
	switch refl.typeof( e )
	case Int32
		std.io.PrintLn( "element Int32" )
	endswitch
	return 0
endfunction

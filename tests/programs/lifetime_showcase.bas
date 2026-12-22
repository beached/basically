' EXPECT: exit 0
' OUTPUT: scope:
' OUTPUT:   make a
' OUTPUT:   make b
' OUTPUT:   leaving
' OUTPUT:   end b
' OUTPUT:   end a
' OUTPUT: copies:
' OUTPUT:   make c
' OUTPUT:   show c
' OUTPUT:   show c2
' OUTPUT:   end c2
' OUTPUT:   end c
' OUTPUT: moves:
' OUTPUT:   make m
' OUTPUT:   show m
' OUTPUT:   end m
' OUTPUT: parameters:
' OUTPUT:   make p
' OUTPUT:   show q!
' OUTPUT:   end q!
' OUTPUT:   show q
' OUTPUT:   end q
' OUTPUT: arrays:
' OUTPUT:   make x
' OUTPUT:   make y
' OUTPUT:   left behind empty
' OUTPUT:   show x taken
' OUTPUT:   end x taken
' OUTPUT:   end y
' OUTPUT:   end empty
' OUTPUT: done
' A tour of the value and lifetime model.  Every object has one owner and is
' destroyed exactly once, when its owner is done with it.  There is no garbage
' collector, no reference counting and no way to refer to a destroyed object

class Tracked
	var name = "empty"
	' The default value, which Take leaves behind
	function Tracked( )
	endfunction
	function Tracked( n as String )
		name = n
		std.io.Print( "  make " + name )
	endfunction
	function ~Tracked( )
		std.io.Print( "  end " + name )
	endfunction
endclass

' Read-only parameters borrow: nothing is copied or destroyed
function Show( t as Tracked )
	std.io.Print( "  show " + t.name )
endfunction

' A mutable parameter changes the caller's object in place
function Rename( t as Tracked mutable, n as String )
	t.name = n
endfunction

' A changed parameter is the function's own value, so the caller's is not
' touched.  It ends with the function
function Shout( t as Tracked )
	t.name = t.name + "!"
	Show( t )
endfunction

' Built directly where the caller wants it: no copy, no extra end
function Make( n as String ) as Tracked
	var t = Tracked( n )
	return t
endfunction

' Objects end in the reverse of the order they were made
function Scope( )
	std.io.Print( "scope:" )
	var a = Tracked( "a" )
	var b = Tracked( "b" )
	std.io.Print( "  leaving" )
endfunction

' a is used again, so b is a copy.  A copy is made without a constructor, and
' each copy ends on its own
function Copies( )
	std.io.Print( "copies:" )
	var a = Tracked( "c" )
	var b = a
	b.name = "c2"
	Show( a )
	Show( b )
endfunction

' a is not used again, so b takes it over: one object, one end
function Moves( )
	std.io.Print( "moves:" )
	var a = Tracked( "m" )
	var b = a
	Show( b )
endfunction

' Rename changes p itself.  Shout's own copy ends when Shout returns
function Parameters( )
	std.io.Print( "parameters:" )
	var p = Tracked( "p" )
	Rename( p, "q" )
	Shout( p )
	Show( p )
endfunction

' An array owns its elements.  Take moves one out and leaves the default value.
' taken was made last, so it ends first, then the array ends its elements in
' reverse order
function Arrays( )
	std.io.Print( "arrays:" )
	var all as Tracked[]
	all.Append( Make( "x" ) )
	all.Append( Make( "y" ) )
	var taken = Take( all[0] )
	taken.name = "x taken"
	std.io.Print( "  left behind " + all[0].name )
	Show( taken )
endfunction

function Main( args as String[] ) as Int32
	Scope( )
	Copies( )
	Moves( )
	Parameters( )
	Arrays( )
	std.io.Print( "done" )
	return 0
endfunction

' EXPECT: exit 0
' OUTPUT: 6 0 3
' OUTPUT: x=1 y=two z=3.5 w=TRUE
' OUTPUT: [] 0
' OUTPUT: 3: a b c
' OUTPUT: 10
' OUTPUT: 1a a1 | 6
' Packs: the rest of a call's arguments.  A function with one is made for
' each call's arguments, as a generic function is, and FOREACH over the pack
' runs its body for each argument, with that argument's type
function Sum( ...values as Int64 ) as Int64
	var total = 0
	foreach value in values
		total = total + value
	next
	return total
endfunction

function Describe( ...args ) as String
	var text = ""
	foreach value in args
		if text.Size( ) > 0 then
			text = text + " "
		endif
		text = text + value as String
	next
	return text
endfunction

function Labelled( names as String[], ...args ) as String
	var text = ""
	var n = 0
	foreach value in args
		if n > 0 then
			text = text + " "
		endif
		text = text + names[n] + "=" + value as String
		n = n + 1
	next
	return text
endfunction

function Count( ...args ) as Int64
	return args.Size( )
endfunction

function Listed( ...args ) as String
	return args.Size( ) as String + ": " + Describe( "a", "b", "c" )
endfunction

' The pack's arguments widen to its type
function Small( ) as Int64
	var a = 1 as Int8
	var b = 2 as Int16
	var c = 3 as Int32
	return Sum( a, b, c, 4 )
endfunction

' A VAR in the body, a nested FOREACH over the same pack, and the pack in a
' loop of its own, where BREAK leaves that loop
function Pairs( ...args ) as String
	var text = ""
	foreach first in args
		var prefix = first as String
		foreach second in args
			if second as String <> prefix then
				text = text + prefix + second as String + " "
			endif
		next
	next
	var total = 0
	for round = 0 to 3
		foreach value in args
			total = total + value as String.Size( )
		next
		if round = 2 then
			break
		endif
	next
	return text + "| " + total as String
endfunction

function Main( args as String[] ) as Int32
	std.io.Print( Sum( 1, 2, 3 ) as String + " " + Sum( ) as String + " " + Count( 1, "x", 2.5 ) as String )
	std.io.Print( Labelled( { "x", "y", "z", "w" }, 1, "two", 3.5, true ) )
	std.io.Print( "[" + Describe( ) + "] " + Count( ) as String )
	std.io.Print( Listed( 1, 2, 3 ) )
	std.io.Print( Small( ) as String )
	std.io.Print( Pairs( "1", "a" ) + "" )
	return 0
endfunction
